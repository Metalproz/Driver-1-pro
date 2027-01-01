/* C590 (Infrastructure #195, 21.11., user: 'turn on every piece of Driver 2 content that exists in the code / data but is switched
 * off'; sweep devtest/infra195/dormant.md, Strategy go 21.11.: D3 (= C512, already ours), D4, D1, D7, D2, D5, each behind its own
 * default-OFF runtime switch). #included by driver_chicago.c after chicago/c587/c587_interact.c.
 *
 * D4 CHI_C590_FOAM=1 - the foam under the bobbing Havana ferry / Rio boat. REDRIVER2 event.c: SetUpEvents GameLevel 1 / 3 make the
 *    ferry (HavanaFerryData: position (425555, 111, -452), rotation 3072) and the boat (RioFerryData: (200384, 256, 387424), rotation 0)
 *    flags 0x8853 (0x800 = bobbing); SetUpEvents also finds FOAM (FindModelPtrWithName). StepEvents, every 0x800 event: foam.rotate
 *    counts down, at 0 it takes ((Random2(0) & 0xF00) >> 8) + 8 frames and flips bit 0x8000. DrawEvents, after the boat: FOAM drawn
 *    at the event position (the boat's lift data[2] taken back out) with the matrix rows (0, 0, +-1), (0, 1, 0), (1, 0, 0) (the
 *    sign = foam.rotate bit 0x8000), depth bias 200, darker at night (SetupPlaneColours 0x282828).
 *    Ours: one C240 extra record (Driver 1's event drawer, as C512's parked trains) with model FOAM (Havana 1460, Rio 1238; its
 *    textures are resident with CHI_U2_EVTEX / texrepack U2_EVENT_TEX_MODELS); the flip = yaw D2 3072 / 1024 (Driver 1's event
 *    drawer only turns about y: the mirrored half of Driver 2's flip is drawn as the 180-degree turn - BEYOND Driver 2 in form only);
 *    the flip timing = Driver 2's 8..23-frame rule with a frame-counter hash for Random2 (deterministic: rewind / replay safe).
 *    Night darkening: Driver 1's event drawer lights the record like the boat (no extra step). Records only while the switch is on
 *    (no list change otherwise). PS1 path: 1 record + a few words of guest state (as C240 / C512). */
static int c590_foam_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C590_FOAM"); v = e && *e == '1'; } return v; }
static int c590_foam_wanted(int city) { return c590_foam_on() && (city == 1 || city == 3); }

static uint32_t c590_hash(uint32_t x) { x ^= x >> 16; x *= 0x7FEB352Du; x ^= x >> 15; x *= 0x846CA68Bu; x ^= x >> 16; return x; }
/* foam.rotate at game frame fc: segments of 8..23 frames (Driver 2's rule), each flips the sign; a pure function of the frame
 * counter (rewind / replay give the same picture), walked incrementally (host cache, restarted when the counter goes back) */
static int c590_foam_flip(uint32_t fc) {
    static uint32_t t = 0, flip = 0, last = 0;
    if (fc < last) { t = 0; flip = 0; }
    last = fc;
    for (;;) {
        uint32_t len = ((c590_hash(t ^ 0xF0A7u) >> 8) & 15u) + 8u;
        if (t + len > fc) break;
        t += len; flip ^= 1u;
    }
    return (int)flip;
}
static void c590_test_cam(int city);
static void c590_foam_frame(int city) {
    c590_test_cam(city);
    if (!c590_foam_wanted(city) || !s240_installed || s240_nextra < 1) return;
    int k = s240_nextra - 1;                                /* the last extra record (Havana / Rio: no mission record in free roam) */
    uint32_t id = city == 1 ? 1460u : 1238u;
    uint32_t m = psx_mod_read_word(MODEL_TABLE_ADDR + 4u * id), a = m & 0x1FFFFFFFu;
    int ok = a >= 0x10000u && a < 0x200000u && c999_real(id, m) && psx_mod_read_half(m + 0xCu) != 0 && psx_mod_read_half(m + 0xCu) <= 120u;
    if (s_u2_run && u2e2_records_wanted()) ok = 0;          /* a Driver 2 mission's own records (u2_events2.c) */
    static const int32_t pos[2][3] = { { 425555, 111, -452 }, { 200384, 256, 387424 } };   /* HavanaFerryData / RioFerryData events */
    const int32_t* p = pos[city == 1 ? 0 : 1];
    int32_t x = (int32_t)(((int64_t)p[0] * s_d2sf_scale) >> 16) + s_d2sf_offx;
    int32_t y = (int32_t)(((int64_t)p[1] * s_d2sf_scale) >> 16);
    int32_t z = (int32_t)(((int64_t)p[2] * s_d2sf_scale) >> 16) + s_d2sf_offz;
    uint32_t fc = psx_mod_read_word(0x800970D8u);
    int flip = c590_foam_flip(fc);
    c240_extra_set(k, ok ? m : 0u, x, y, z, (flip ? 3072 : 1024) + 3072, (uint16_t)id);   /* + 3072 = C240's record rule (C512) */
    static int told = -1;
    if (told != ok) {
        told = ok;
        fprintf(stdout, "driver.chicago: C590 f%u FOAM (model %u, %u vertices) %s at D1 (%d, %d, %d), record %d\n", (unsigned)fc, (unsigned)id,
                (unsigned)(a >= 0x10000u && a < 0x200000u ? psx_mod_read_half(m + 0xCu) : 0u), ok ? "shown" : "NOT shown", (int)x, (int)y, (int)z, k);
    }
}
/* test aid CHI_C590_CAM="dx,dz,y,pitch" (runner only, never in a probe): Driver 1's fixed camera (mode 5, as C528's test camera)
 * held at the boat + (dx, dz) Driver 2 units, D1 height y (negative = up), pitch (Driver 1 angle units), looking at the boat */
static void c590_test_cam(int city) {
    static int on = -1; static int32_t q[4];
    if (on < 0) { const char* e = getenv("CHI_C590_CAM"); on = e && sscanf(e, "%d,%d,%d,%d", &q[0], &q[1], &q[2], &q[3]) == 4; }
    if (!on || (city != 1 && city != 3)) return;
    static const int32_t pos[2][2] = { { 425555, -452 }, { 200384, 387424 } };
    const int32_t* p = pos[city == 1 ? 0 : 1];
    int32_t cx = u2_to_d1(p[0] + q[0], 0), cz = u2_to_d1(p[1] + q[1], 1), bx = u2_to_d1(p[0], 0), bz = u2_to_d1(p[1], 1);
    int32_t yaw = (int32_t)lround(atan2((double)(cx - bx), (double)(bz - cz)) * 2048.0 / 3.14159265358979) & 4095;   /* Driver 1's camera yaw turns the other way round in x */
    u2kp_code(1);
    psx_mod_write_byte(KP_MODE, 5); psx_mod_write_byte(KP_TRACK, 0);
    psx_mod_write_word(KP_POS, (uint32_t)cx); psx_mod_write_word(KP_POS + 4u, (uint32_t)q[2]); psx_mod_write_word(KP_POS + 8u, (uint32_t)cz);
    psx_mod_write_half(KP_ANG, (uint16_t)(q[3] & 4095)); psx_mod_write_half(KP_ANG + 2u, (uint16_t)yaw); psx_mod_write_half(KP_ANG + 4u, 0);
}

/* D1 CHI_C590_POWER=1 - Havana's 'I have the power' easter egg. REDRIVER2 pedest.c IHaveThePower (comment 'Havana easter egg near the
 *    entrance cemetery'), called every frame from ProcessTannerPad (Tanner on foot), GameLevel 1 only: Tanner outside x -232147..-231749
 *    / z -236229..-235831 (Driver 2 units) -> if bPower: bPower = 0, gWeather = oldWeather (the weather back); inside, with
 *    TANNER_PAD_POWER (CIRCLE) held: the first time oldWeather = gWeather, bPower = 1, gWeather = WEATHER_RAIN; powerCounter++, for
 *    counter < 20 every car (controlType != NONE) gets hd.acc += (0x9000, 0, 0) and hd.aacc += point x force (point (0, 0, 90): yaw
 *    90 x 0x9000 >> 12 = 810), counter > 48 -> 0. handling.c: linearVelocity += acc / angularVelocity += aacc once a frame;
 *    wheelforces.c GRAVITY_FORCE -7456 ('D1 has -10922').
 *    Ours: Take a Ride only (Driver 1 game type 0x17, no Driver 2 mission: user rule 'never in missions' - Driver 2 itself has no
 *    such check), Tanner = C204's on-foot block, CIRCLE = pad word 0x8009705C bit 0x20. The rain = Driver 1's rain byte 0x80096AA8
 *    (0x80 = rain; read every frame by the sky dome, wet roads, rain drops, grip) set while bPower, the saved byte written back
 *    when he leaves the zone or the level ends (a new level / rewind / mission); a level that already rains is left as it is
 *    (Driver 2: gWeather = RAIN = no change). The shove = Driver 1 car velocity (+0x40 x, +0x50 yaw) += Driver 2's numbers x
 *    10922 x 1.32 / 7456 (Driver 1's gravity in the Driver 2 cities (C267 x 1.32) over Driver 2's) for every car in Driver 1's
 *    active list except car 0 (Tanner's body); record +2 = 1 (scenery test, as CHAOS). State = a guest block (rewind / replay safe).
 *    PS1 path: integer guest code (a pad / zone test + 2 bytes); no host-only part. Test aid CHI_C590_POWER_LOG=1. */
static int c590_power_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C590_POWER"); v = e && *e == '1'; } return v; }
#define C590_MAGIC 0x30393543u                                  /* "C590" */
typedef struct { int32_t magic, last_fc, power, counter, old_rain, mission; } C590State;
static uint32_t s590_guest;
static void c590_power_frame(void) {
    if (!c590_power_on()) return;
    int city = chicago_active() && s_d2sf && s_d2sf_scale > 0 ? s_assets_city : -1;
    int ride = city == D2C_HAVANA && !s_u2_run && psx_mod_read_word(0x800967F4u) == 0x17u;
    if (!s590_guest) { if (!ride) return; s590_guest = psx_mod_alloc_guest_memory((sizeof(C590State) + 15u) & ~15u, 16u); if (!s590_guest) return; }
    C590State st;
    for (uint32_t k = 0; k < sizeof st / 4u; k++) ((uint32_t*)&st)[k] = psx_mod_read_word(s590_guest + 4u * k);
    int32_t fc = (int32_t)psx_mod_read_word(U2_FRAME);
    int mission = 50 + 2 * city + (s_chi_night ? 1 : 0);
    if (st.magic != C590_MAGIC || fc < st.last_fc || st.mission != mission) {   /* a new level / rewind: never carry the rain over */
        if (st.magic == C590_MAGIC && st.power && ride) psx_mod_write_byte(0x80096AA8u, (uint8_t)st.old_rain);
        memset(&st, 0, sizeof st); st.magic = C590_MAGIC; st.mission = mission;
    }
    st.last_fc = fc;
    int32_t tx, tz;
    int on_foot = ride && chi_c204_action_state(&tx, &tz) >= 0;
    int32_t px = on_foot ? u2_to_d2(tx, 0) : 0, pz = on_foot ? u2_to_d2(tz, 1) : 0;
    int inside = on_foot && px <= -231749 && px >= -232147 && pz >= -236229 && pz <= -235831;
    /* #202 (Strategy probe-57 plan: 'POWER must match D2'): CHI_C590_POWER_D2=1 (default OFF) - Driver 2 calls IHaveThePower only
     * from ProcessTannerPad (Tanner on foot), so a car entered inside the zone keeps the rain (bPower stays 1) until Tanner is next
     * on foot outside the zone (then 'restore weather back') or the level ends (the reset above). OFF = #195's rule (restored at
     * once when he gets into a car). */
    static int pd2 = -1; if (pd2 < 0) { const char* e = getenv("CHI_C590_POWER_D2"); pd2 = e && *e == '1'; }
    if (pd2 && ride && !on_foot && st.power) {
        if (psx_mod_read_word(s590_guest + 4u) != (uint32_t)st.last_fc) psx_mod_write_word(s590_guest + 4u, (uint32_t)st.last_fc);
        return;
    }
    if (!inside) {
        if (st.power) {                                         /* 'if player gets out the zone, restore weather back' */
            st.power = 0;
            psx_mod_write_byte(0x80096AA8u, (uint8_t)st.old_rain);
            fprintf(stdout, "driver.chicago: C590 f%d I have the power: off (rain byte back to %02x; Tanner %s at D2 (%d, %d))\n", (int)fc,
                    (unsigned)st.old_rain, on_foot ? "on foot" : "not on foot", (int)px, (int)pz);
        }
    } else if (psx_mod_read_half(0x8009705Cu) & 0x20u) {        /* TANNER_PAD_POWER = CIRCLE */
        if (!st.power) {
            st.old_rain = psx_mod_read_byte(0x80096AA8u);
            st.power = 1;
            psx_mod_write_byte(0x80096AA8u, 0x80u);              /* gWeather = WEATHER_RAIN */
            fprintf(stdout, "driver.chicago: C590 f%d I have the power: rain on (byte was %02x)\n", (int)fc, (unsigned)st.old_rain);
        }
        st.counter++;
        if (st.counter < 20) {                                   /* make cars go crazy */
            int na = (int)psx_mod_read_word(0x80097030u);
            int32_t dv = (int32_t)lround(36864.0 * 10922.0 * 1.32 / 7456.0), dw = (int32_t)lround(810.0 * 10922.0 * 1.32 / 7456.0);
            int n = 0;
            for (int k = 0; k < na && k < 32; k++) {
                uint32_t car = psx_mod_read_word(0x8009AC48u + 4u * (uint32_t)k) | 0x80000000u;
                if (car < 0x8009B0A4u + 0x18Cu || car > 0x8009B0A4u + 0x18Cu * 24u || (car - 0x8009B0A4u) % 0x18Cu) continue;   /* not car 0 */
                psx_mod_write_word(car + 0x40u, psx_mod_read_word(car + 0x40u) + (uint32_t)dv);
                psx_mod_write_word(car + 0x50u, psx_mod_read_word(car + 0x50u) + (uint32_t)dw);
                int r = (int)((car - 0x8009B0A4u) / 0x18Cu) - 1;
                if (r >= 0 && r < 24) psx_mod_write_byte(0x80098950u + 0x50u * (uint32_t)r + 2u, 1u);
                n++;
            }
            static int lg = -1; if (lg < 0) { const char* e = getenv("CHI_C590_POWER_LOG"); lg = e && *e == '1'; }
            if (lg || st.counter == 1) fprintf(stdout, "driver.chicago: C590 f%d I have the power: counter %d, %d car(s) shoved (dv %d, spin %d)\n",
                                               (int)fc, (int)st.counter, n, (int)dv, (int)dw);
        }
        if (st.counter > 48) st.counter = 0;
    }
    for (uint32_t k = 0; k < sizeof st / 4u; k++)
        if (psx_mod_read_word(s590_guest + 4u * k) != ((uint32_t*)&st)[k]) psx_mod_write_word(s590_guest + 4u * k, ((uint32_t*)&st)[k]);
}

/* D2 CHI_C590_SIT=1 - Tanner sits on Driver 2's seats. REDRIVER2 pedest.c ProcessTannerPad: TRIANGLE with no Tanner-action point ->
 *    'enter the nearest car if possible', else 'attempt to sit down': FindTannerASeat (LUMP_CHAIR 33 records {x, z, rotation, index},
 *    end rotation 9999; the nearest within |dx|, |dz| < 900 and FIXED(dx^2 + dz^2) < 6 (~156 units) -> Tanner put ON the seat,
 *    dir.vy = rotation) -> SetupTannerSitDown (PED_ACTION_SIT, speed 0, frame1 0) -> TannerSitDown: frames 0..15 with position.vy
 *    += 3 a frame, frame 15 = held (bFreezeAnimation), TRIANGLE (tannerPad & TANNER_PAD_ACTION) -> flags |= 4 = the same animation
 *    backwards with vy -= 3 a frame, frame 0 -> fpAgitatedState NULL (standing, the rest state).
 *    Ours: the state machine in chicago/c204/tanner.c (C204_ST_SIT, motion lump 7 = Driver 2's SIT, already in tanner.tpk); the seat
 *    list = the package's c274_chairs.bin (Driver 2's own LUMP_CHAIR, the file C274 / C479 already give Driver 1's seated peds),
 *    read here per city. While seated TRIANGLE stands him up (no car entry from the bench: ours waits for the stand-up - Driver 2
 *    would enter a car that came within reach meanwhile); then TRIANGLE gets into a car as usual. Driver 2 cities only (Driver 1
 *    has no seat data for Tanner). PS1 path: guest code in C204's on-foot step + the seat lump (no host-only part). */
static int s590_sit = -1;
int chi_c590_sit_on(void) {
    if (s590_sit < 0) { const char* e = getenv("CHI_C590_SIT"); s590_sit = e && *e == '1'; }
    return s590_sit && chicago_active() && s_d2sf && s_d2sf_scale > 0 && s_assets_city >= 0;
}
static int32_t* s590_seat; static int s590_nseat, s590_seat_city = -9; static int32_t s590_ox, s590_oz;
int chi_c590_seat(void* user, int x, int z, int* sx, int* sz, short* rot) {
    (void)user;
    if (!chi_c590_sit_on()) return 0;
    if (s590_seat_city != s_assets_city) {                  /* the city's c274_chairs.bin: "C274", ox, oz, n, n x {x, z (D2), u16 rot, pad} */
        s590_seat_city = s_assets_city; s590_nseat = 0;
        FILE* f = fopen(apath("c274_chairs.bin"), "rb");
        uint8_t h[16];
        if (f && fread(h, 1, 16, f) == 16u && !memcmp(h, "C274", 4)) {
            s590_ox = le32(h + 4); s590_oz = le32(h + 8);
            int32_t n = le32(h + 12);
            if (n < 0) n = 0;
            if (n > 4096) n = 4096;
            free(s590_seat); s590_seat = (int32_t*)malloc(sizeof(int32_t) * 3u * (size_t)(n ? n : 1));
            for (int32_t i = 0; s590_seat && i < n; i++) {
                uint8_t r[12];
                if (fread(r, 1, 12, f) != 12u) break;
                s590_seat[3 * i] = le32(r); s590_seat[3 * i + 1] = le32(r + 4); s590_seat[3 * i + 2] = le16(r + 8);
                s590_nseat = i + 1;
            }
        }
        if (f) fclose(f);
        fprintf(stdout, "driver.chicago: C590 %d Driver 2 seats for Tanner (%s)\n", s590_nseat, s_d2c[s_assets_city].name);
    }
    double px = (x - s590_ox) / 1.32, pz = (z - s590_oz) / 1.32;   /* Tanner in Driver 2 units (the file's frame) */
    int best = -1; int64_t bd = 6;
    for (int i = 0; i < s590_nseat; i++) {
        int64_t dx = llabs((int64_t)lround(s590_seat[3 * i] - px)), dz = llabs((int64_t)lround(s590_seat[3 * i + 1] - pz));
        if (dx >= 900 || dz >= 900) continue;
        int64_t d = (dx * dx + dz * dz) >> 12;                 /* FIXED(dx * dx + dz * dz) */
        if (d < bd) { bd = d; best = i; }
    }
    if (best < 0) {
        static uint32_t lt;                                     /* (log) the nearest seat when none is in reach, one line a second */
        uint32_t fc = psx_mod_read_word(0x800970D8u);
        if (fc - lt >= 30u) {
            lt = fc;
            double nd = 1e18; int ni = -1;
            for (int i = 0; i < s590_nseat; i++) { double ex = s590_seat[3 * i] - px, ez = s590_seat[3 * i + 1] - pz, d = ex * ex + ez * ez; if (d < nd) { nd = d; ni = i; } }
            if (ni >= 0) fprintf(stdout, "driver.chicago: C590 f%u no seat in reach: nearest %d at %.0f (Driver 2 needs < ~156)\n", (unsigned)fc, ni, sqrt(nd));
        }
        return 0;
    }
    *sx = (int)lround(s590_seat[3 * best] * 1.32) + s590_ox;
    *sz = (int)lround(s590_seat[3 * best + 1] * 1.32) + s590_oz;
    *rot = (short)(s590_seat[3 * best + 2] & 4095);
    fprintf(stdout, "driver.chicago: C590 f%u Tanner sits on seat %d at D2 (%d, %d) rotation %d\n", (unsigned)psx_mod_read_word(0x800970D8u),
            best, (int)s590_seat[3 * best], (int)s590_seat[3 * best + 1], (int)*rot);
    return 1;
}

/* D5 (environment ambience zones, envsound.c AddEnvSounds): NOT built - stopped per Strategy's rule ('if SPU is too tight, stop and
 *    report'): all 24 SPU voices are taken by Driver 1 (sound channels 0..15 own voices 0..15, one each; voices 16..23 are keyed by
 *    the car engine sounds all the time - runner c590_spu 'voices keyed', baseline drive: 16..23 active in every sample); Driver 2
 *    plays up to 4 ambience zones at once, which would mean locking up to 4 of Driver 1's 6 one-shot channels 10..15 (crash / hit /
 *    horn sounds) on top of C383 / C505 / C528 / C587. A first build on voices 16..19 fought the engine sounds (re-keyed voice 16
 *    every few frames) and was removed. Zone table + sample list: devtest/infra195/dormant.md D5, NOTES '#195 C590'. */
