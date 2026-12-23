/* C364-C366 (Infrastructure #118, 11.11.; included by driver_chicago.c): Driver 2 look ports for the Driver 2 cities only
 * (user YES 11.11.). Each part behind its own runtime switch, default ON since #118's build-wip window 11.11. (CHI_C364 / CHI_C365 / CHI_C366 = 0: off).
 * Driver 1 cities and classic: nothing here acts (every branch needs a Driver 2 city running in the D2 slot).
 *
 * C365 headlight pools = Driver 2's PlacePoolForCar (REDRIVER2 debris.c; AddNightLights cosmetic.c; in-car: cars.c DrawCar).
 *   Driver 1's FUN_80040BAC is its direct ancestor (same 12-point front pool from 4 sQuads with the bright vertex 1, the same
 *   per-vertex MapHeight with a 500 tolerance, the same textured back pool FT4 at r / 2, the same in-car variant and -800 sort).
 *   What differs, all ported here:
 *   (a) the shape: Driver 2's points (x 136 / 344 / 21 / 143 / 82, front edge -(colBox.vz + 50), throw 1160 / 1060, in-car
 *       +600 / -400 / +10; back pool x +-204 from colBox.vz - 10, 204 deep) with the car's own colBox (x 1.32) instead of
 *       Driver 1's fixed x 200 / 600 / 210 / 30 / 120, z -550 .. -2250: the rotation hook (FUN_8004EAC0 from 0x80040DDC /
 *       0x80040E38) writes each point before Driver 1 rotates it;
 *   (b) the colour: Driver 2 (128, 120, 110) x (lights x 5) >> 4 = (80, 75, 68) for 2 lights (C301 made Driver 1's grey 80):
 *       the pool's gouraud quads (G4 0x3A / clipped G3 0x32, each followed by Driver 1's null FT3) get g = r x 120 / 128,
 *       b = r x 110 / 128 after the pool is built (the walk over the primitives the pool added; grey vertices only);
 *   (c) the sort: LightSortCorrect -200 (Driver 1 -90: code word 0x80040D40; C281 accepts it);
 *   (d) the height tolerance 500 D2 = 660 D1 (code words 0x80040EBC / 0x80040ED4 slti 0x1F5 -> 0x295) and the MapHeight
 *       query y = the car's y (Driver 1 left it stale; Driver 2 uses the car's height: multi-level roads).
 *   M8: (a) / (d) as data + exe words (a per-model point table), (b) host-only (guest: three loads at FUN_8002B9BC's colour
 *   stores from a per-quad table), (c) exe word.
 *
 * C366 light streaks = Driver 2's lamp streaks (debris.c PreLampStreak / find_lamp_streak / ShowLight trails, main.c calls
 *   PreLampStreak every frame). Driver 1 has the whole machinery (FUN_800430B8 = PreLampStreak, FUN_8004315C =
 *   find_lamp_streak, FUN_8004449C = ShowLight with the trail branch, Known_Lamps 0x800B738C, NewLamp 0x800BBDD0, count
 *   0x80097448, LightIndex 0x80097464) but calls PreLampStreak only at the level start (FUN_8002360C), so no lamp ever owns a
 *   streak slot. Here: PreLampStreak once per game frame (frame counter 0x80097534) in every Driver 2 city -> traffic lights
 *   (FUN_8004343C = AddTrafficLight) streak like Driver 2's. Havana: Driver 2 draws its SLIGHT1 street lamps with
 *   AddSmallStreetLight (objanim.c GameLevel 1 type 2: offset (230, -1090, 0), type 0: halo 25 colour 140 + ShowLight1 150
 *   colour 45 + streak); ours (kind 3, SLIGHT01) went through Driver 1's AddLightEffect FUN_80042EBC (halo 400, no streak).
 *   In Havana FUN_80042EBC is switched (code words) to read the ShowLight size / the second call's size from its frame
 *   (0x4C / 0x4E), the cd byte from the frame (no sb zero), and its reflection call becomes ShowLight1 (FUN_8004428C, light
 *   texture, colour 45); the MapHeight entry inside it (ra 0x80043028) sets per lamp: kind 3 = D2's offset rotated by the
 *   object's quadrant, halo 33 / glow 198 (x 1.32), colour 140, streak slot (find_lamp_streak on the guest tables), damaged-
 *   lamp flicker (Driver 1's table 0x800B8190 = Driver 2's damaged_lamp); kind 2 (DLIGHT1 -> SLIGHT00) keeps 400, no glow, no
 *   streak. The dispatcher's second kind-3 call (the same lamp again) is skipped in Havana (0x80053134 j -> end).
 *   Las Vegas' AddSmallStreetLight only inside one block (objanim.c) and Rio's unused type 4: not ported (known limit).
 *   M8: PreLampStreak per frame = one jal in the frame loop (host-only now); the Havana words = an exe patch set per city; the
 *   per-lamp sizes / offsets = host-only (guest: the same in a small cave).
 */
static int c364_sw(const char* n) { const char* e = getenv(n); return e && *e == '1'; }
static int c364_sw_on(const char* n) { const char* e = getenv(n); return !(e && *e == '0'); }   /* default ON since #118's window 11.11. */
static int c365_on(void) { static int v = -1; if (v < 0) v = c364_sw_on("CHI_C365"); return v; }
static int c366_on(void) { static int v = -1; if (v < 0) v = c364_sw_on("CHI_C366"); return v; }
/* C380 (#123): fixes from the independent review #122 (default ON since #123's window 13.11.; =0 off) */
static int c393_on(void) { static int v = -1; if (v < 0) v = c364_sw_on("CHI_C393"); return v; }   /* C393 (#123), default ON since #123's window (=0 off) */
void chi_c204_body_begin(uint32_t car); void chi_c204_body_end(uint32_t car);
static int c380_on(void) { static int v = -1; if (v < 0) v = c364_sw_on("CHI_C380"); return v; }   /* default ON since #123's window (=0 off) */
static int s_c364_ab = 1;                          /* test aid CHI_C364_ABFILE: the ports act only while that file exists */
static void c364_ab_poll(void) {
    static const char* f = (const char*)1;
    if (f == (const char*)1) f = getenv("CHI_C364_ABFILE");
    if (!f || !*f) return;
    static uint32_t n;
    if ((n++ & 7u) == 0u) { FILE* g = fopen(f, "rb"); s_c364_ab = g != NULL; if (g) fclose(g); }
}
static int c366_dbg(void) { static int v = -1; if (v < 0) v = c364_sw("CHI_C366_DEBUG"); return v; }
static int c364_night_sw(void) { static int v = -1; if (v < 0) v = c364_sw("CHI_C364_NIGHT"); return v; }
/* a level is running (C84 heartbeat: an in-level hook within LVL_BEAT_MAX vblanks): nothing here in the frontend / card
 * screens (c306 gate: the frontend reuses the lamp tables' RAM) */
static int c364_in_level(void) { return s_lvl_seen && s_vbl_n - s_lvl_beat <= LVL_BEAT_MAX; }
static int c364_d2(void) { return s_c364_ab && s_slot_enabled && chicago_active() && d2_city() >= 0 && c364_in_level(); }

/* one code word, switched only between Driver 1's word and ours (anything else: left alone, logged once) */
typedef struct { uint32_t a, orig, ours; } C364W;
static int c364_words(const C364W* w, int n, int want, int* bad, const char* tag) {
    if (*bad) return 0;
    for (int i = 0; i < n; i++) {
        uint32_t cur = psx_mod_read_word(w[i].a);
        if (cur != w[i].orig && cur != w[i].ours) {
            *bad = 1;
            fprintf(stdout, "driver.chicago: %s: unexpected word %08x at %08x, left alone\n", tag, (unsigned)cur, (unsigned)w[i].a);
            fflush(stdout);
            return 0;
        }
    }
    for (int i = 0; i < n; i++) {
        uint32_t v = want ? w[i].ours : w[i].orig;
        if (psx_mod_read_word(w[i].a) != v) psx_mod_write_code_word(w[i].a, v);
    }
    return 1;
}

/* ================================================= C365 ================================================= */
static C364W k_c365w[] = {
    { 0x80040D40u, 0x2402FFA6u, 0x2402FF38u },   /* addiu v0, zero, -90 -> -200 (LightSortCorrect of the head pool) */
    { 0x80040EBCu, 0x284201F5u, 0x28420295u },   /* slti v0, v0, 0x1F5 -> 0x295 (height tolerance 500 D2 = 660 D1) */
    { 0x80040ED4u, 0x284201F5u, 0x28420295u },
};
/* C380 test aid (#123): CHI_C380_T = flags 'sort90' (Driver 1's -90 sort), 'tol500' (Driver 1's 500 tolerance), 'noqy'
 * (no MapHeight query y), 'nolobe' / 'noback' (head / back pool of the port off) to isolate the review's C365 items */
static int c380_t(const char* f) { const char* e = getenv("CHI_C380_T"); return e && strstr(e, f) != NULL; }
static void c380_t_words(void) {
    static int done;
    if (done) return;
    done = 1;
    /* C380 (#123, review C365-1: grey head-pool wedges over the player car's roof edges at dawn / dusk): Driver 2's
     * LightSortCorrect -200 is relative to Driver 2's car OT placement; Driver 1's car body sits at OT + 0x20 with its own
     * pool correction -90 calibrated to it. With -200 the pool's side wedges sort in front of the car's edges (isolated:
     * the wedges vanish with -90 alone, tolerance / query y irrelevant) -> Driver 1's -90 kept (the in-car -800 is
     * Driver 1's own branch either way). */
    if (c380_t("sort90") || c380_on()) k_c365w[0].ours = k_c365w[0].orig;
    if (c380_t("tol500")) { k_c365w[1].ours = k_c365w[1].orig; k_c365w[2].ours = k_c365w[2].orig; }
}
static int s_c365_bad, s_c365_mode = 0;
static struct {
    int act;                 /* this pool is ours (Driver 2 city, switch on) */
    uint32_t car, front, incar, base;
    int32_t bz;              /* the car's colBox.vz x 1.32 (half length) */
    uint32_t ptr0; int pend; /* tint walk: primitive pointer at the front pool's start */
    uint32_t bptr0; int bpend; /* C380: back pool guard walk */
} s365;
static int c365_active(void) { return c365_on() && c364_d2(); }
static void c365_frame(void) {                    /* code words: ours in a Driver 2 city, Driver 1's otherwise */
    int want = c365_active();
    c380_t_words();
    if (c380_on() && psx_mod_read_word(0x80040D40u) == 0x2402FF38u) psx_mod_write_code_word(0x80040D40u, 0x2402FFA6u);   /* C380: an old -200 (state load) */
    if (want == s_c365_mode) {                        /* on: re-assert (a rewind / state load may restore old words) */
        if (want && !s_c365_bad) c364_words(k_c365w, (int)(sizeof k_c365w / sizeof k_c365w[0]), 1, &s_c365_bad, "C365");
        return;
    }
    if (c364_words(k_c365w, (int)(sizeof k_c365w / sizeof k_c365w[0]), want, &s_c365_bad, "C365 pool")) {
        s_c365_mode = want;
        fprintf(stdout, "driver.chicago: C365 Driver 2 headlight pools %s\n", want ? "on" : "off (Driver 1)");
        fflush(stdout);
    }
}
static int32_t c365_half_len(uint32_t car) {      /* Driver 2 colBox.vz x 1.32 of the car's model (0 = unknown) */
    int32_t z = 0;
    if (car == 0u) {
        int32_t pm = chi_c204_player_model();     /* C204: a taken car = its own model */
        if (pm >= 1 && pm <= 4) z = (int16_t)psx_mod_read_half(CBXT + 8u * (uint32_t)pm + 2u);
        else if (pm == 5) z = (int32_t)(psx_mod_read_word(0x800933B0u) & 0xFFFFu);
        else { uint32_t c = psx_mod_read_word(0x8009683Cu) & 3u; if (s_car_box_n == 12u) z = s_car_box[3 * c + 2]; }
    } else if (car < 24u) {
        uint32_t m = psx_mod_read_byte(0x8009B0A6u + 0x18Cu * car);
        if (m >= 1u && m <= 4u) z = (int16_t)psx_mod_read_half(CBXT + 8u * m + 2u);
        else if (m == 5u) z = (int32_t)(psx_mod_read_word(0x800933B0u) & 0xFFFFu);
    }
    return z > 100 && z < 2500 ? z : 0;
}
/* FUN_80040BAC entry (beam_entry): a0 car, a1 colour, a2 1 = head pool / 0 = back pool */
static void c365_tint_flush(void);
static void c365_begin_impl(struct CPUState* cpu) {
    c365_tint_flush();
    s365.act = 0;
    if (!c365_active() || s_c365_mode != 1) return;
    s365.car = cpu->gpr[4]; s365.front = cpu->gpr[6] != 0u; s365.base = 0u;
    s365.incar = s365.front && psx_mod_read_byte(0x80096897u) == 2u && s365.car == psx_mod_read_word(0x8009688Cu);
    s365.bz = c365_half_len(s365.car);
    if (!s365.bz) {                                /* unknown model: Driver 1's pool */
        if (c366_dbg()) { static uint32_t nu; if (nu++ < 20u) fprintf(stdout, "driver.chicago: C365UNK car %u model %u\n", (unsigned)s365.car,
            (unsigned)(s365.car < 24u ? psx_mod_read_byte(0x8009B0A6u + 0x18Cu * s365.car) : 99u)); }
        return;
    }
    if ((s365.front && c380_t("nolobe")) || (!s365.front && c380_t("noback"))) return;   /* C380 test aid */
    s365.act = 1;
    if (s365.front) {
        uint32_t db = psx_mod_read_word(0x80097530u);
        s365.ptr0 = psx_mod_read_word(db); s365.pend = 1;
    } else if (c380_on() && !c380_t("noguard")) {
        uint32_t db = psx_mod_read_word(0x80097530u);
        s365.bptr0 = psx_mod_read_word(db); s365.bpend = 1;
    }
}
static int32_t c365_s(int32_t v) { return (int32_t)((v * 132 + (v >= 0 ? 50 : -50)) / 100); }   /* D2 -> D1 units */
/* the point FUN_8004EAC0 is about to rotate (rotpoint_entry): 1 = written (skip Driver 1's C148 scaling) */
static int c365_point_impl(struct CPUState* cpu, uint32_t ra) {
    if (s365.act && c366_dbg()) { static uint32_t np; if (np++ < 30u) fprintf(stdout, "driver.chicago: C365PT ra %08x a0 %08x car %u front %u bz %d\n", (unsigned)ra, (unsigned)cpu->gpr[4], (unsigned)s365.car, (unsigned)s365.front, (int)s365.bz); }
    if (!s365.act || (ra != 0x80040DDCu && ra != 0x80040E38u)) return 0;
    uint32_t v = cpu->gpr[4];
    int32_t x, z;
    if (ra == 0x80040DDCu) { x = 0; z = c365_s(-500); }                    /* smid: the pool's MapHeight reference */
    else {
        if (!s365.base) s365.base = v;
        uint32_t k = (v - s365.base) / 16u;
        if (k > 11u || (v - s365.base) % 16u) return 0;
        static const int16_t fx[12] = { 136, -344, -21, -143, 344, -136, 143, 21, -82, -82, 82, 82 };
        int32_t z3 = -(s365.bz + c365_s(50));
        if (!s365.front) {                                                  /* back pool (sub_level 0) */
            if (k > 3u) return 0;
            int32_t b3 = s365.bz - c365_s(10), b1 = b3 + c365_s(204);
            x = (k & 1u) ? c365_s(204) : -c365_s(204);
            z = k < 2u ? b1 : b3;
        } else {
            int32_t z8 = z3 - c365_s(1160), z1, z9 = z3;
            if (s365.incar) { z1 = z8 + c365_s(600); z8 -= c365_s(400); z9 = z3 + c365_s(10); }
            else z1 = z8 + c365_s(100);
            static const uint8_t which[12] = { 1, 1, 3, 3, 1, 1, 3, 3, 8, 9, 8, 9 };   /* s1[k].vz = s1[which].vz */
            x = c365_s(fx[k]);
            z = which[k] == 1 ? z1 : which[k] == 3 ? z3 : which[k] == 8 ? z8 : z9;
        }
    }
    if (minis_now()) { x /= 4; z /= 4; }                                    /* C252 MINIS: the pool shrinks with the car */
    psx_mod_write_word(v, (uint32_t)x);
    psx_mod_write_word(v + 8u, (uint32_t)z);
    return 1;
}
/* MapHeight entry from the pool (ra 0x80040E10 smid / 0x80040EB0 per point): the query y = the car's y (Driver 2) */
static void c365_mapheight_impl(struct CPUState* cpu) {
    if (!s365.act || c380_t("noqy")) return;
    uint32_t ra = cpu->gpr[31];
    if (ra != 0x80040E10u && ra != 0x80040EB0u) return;
    uint32_t car = 0x8009B0A4u + 0x18Cu * s365.car;
    psx_mod_write_word(cpu->gpr[4] + 4u, psx_mod_read_word(car + 0xCCu));
}
/* (b) the warm tint on the pool's gouraud quads: walk the primitives from the head pool's start up to the current pointer;
 * only a G4 0x3A (9 words) / clipped G3 0x32 (7 words) directly followed by Driver 1's null FT3 (8 words, code 0x24, x0 = -1)
 * is touched, and only its grey vertices (r = g = b): idempotent. */
/* C380 (#123, review C365-2: the red back pool spreading from the bumper to the screen bottom on the sloped Morro road):
 * Driver 2's back pool (204 x 204 behind colBox.vz - 10, x 1.32) reaches further toward the chase camera than Driver 1's
 * (z 450..750); where Driver 1's camera is pushed in close (walls / the Morro tower) or the road behind rises, its far
 * edge comes to or past the camera and FUN_80040BAC (which, unlike PlacePoolForCar's average OTZ test, only tests the
 * SZ of vertex 2) projects it as a V down to the screen bottom. Guard: the textured back-pool FT4 (code 0x2E) whose
 * vertices leave the screen downward (y > 300) or sideways (|x - 256| > 640) is blanked (colour 0 = additive nothing):
 * a pool that reaches the camera is never a glow on the road. */
static void c380_backpool_flush(void) {
    if (!s365.bpend) return;
    s365.bpend = 0;
    uint32_t db = psx_mod_read_word(0x80097530u), end = psx_mod_read_word(db), p = s365.bptr0;
    if (end < p || end - p > 0x400u) return;
    int guard = 0;
    while (p + 40u <= end && guard++ < 16) {
        uint32_t n = psx_mod_read_word(p) >> 24;
        if (n == 0u) break;
        if (n == 9u && psx_mod_read_byte(p + 7u) == 0x2Eu) {
            int bad = 0;
            for (uint32_t k = 0; k < 4u; k++) {
                uint32_t xy = psx_mod_read_word(p + 8u + 8u * k);
                int32_t x = (int16_t)(xy & 0xFFFFu), y = (int16_t)(xy >> 16);
                if (y > 300 || x < -384 || x > 896) bad = 1;
            }
            if (bad) {
                psx_mod_write_word(p + 4u, 0x2E000000u);
                if (c366_dbg()) { static uint32_t nb; if (nb++ < 20u) fprintf(stdout, "driver.chicago: C380 back pool blanked (reaches the camera)\n"); }
            }
            break;
        }
        p += 4u * (n + 1u);
    }
}
static void c365_tint_flush(void) {
    c380_backpool_flush();
    if (!s365.pend) return;
    s365.pend = 0;
    uint32_t db = psx_mod_read_word(0x80097530u), end = psx_mod_read_word(db), p = s365.ptr0;
    if ((p & 0x1FFFFFFFu) >= 0x00F00000u + 0x100000u || end < p || end - p > 0x4000u) return;
    int guard = 0;
    while (p + 8u <= end && guard++ < 256) {
        uint32_t tag = psx_mod_read_word(p), n = tag >> 24;
        if (n == 0u) break;
        uint32_t q = p + 4u * (n + 1u);
        uint32_t code = psx_mod_read_byte(p + 7u);
        if (((code == 0x3Au && n == 8u) || (code == 0x32u && n == 6u)) && q + 12u <= end && (psx_mod_read_word(q) >> 24) == 7u
            && psx_mod_read_byte(q + 7u) == 0x24u && psx_mod_read_half(q + 8u) == 0xFFFFu) {
            uint32_t nv = code == 0x3Au ? 4u : 3u;
            for (uint32_t k = 0; k < nv; k++) {
                uint32_t a = p + 4u + 8u * k, c = psx_mod_read_word(a);
                uint32_t r = c & 0xFFu, g = (c >> 8) & 0xFFu, b = (c >> 16) & 0xFFu;
                if (r == 0u || r != g || r != b) continue;
                psx_mod_write_word(a, (c & 0xFF000000u) | r | ((r * 120u / 128u) << 8) | ((r * 110u / 128u) << 16));
            }
        }
        p = q;
    }
}

/* ================================================= C366 ================================================= */
#define C366_KNOWN   0x800B738Cu     /* Known_Lamps[20] x 0x18: trails +0, id +0x10, clock +0x14, set +0x16 */
#define C366_NEW     0x800BBDD0u     /* NewLamp[20] */
#define C366_COUNT   0x80097448u     /* StreakCount1 */
#define C366_FRAME   0x80097534u     /* FrameCnt (the trails' clock) */
static int s_c366_bad, s_c366_mode = 0;
static uint32_t s_c366_last = 0xFFFFFFFFu, s_c366_rng = 0x2545F491u;
static void c366_prelampstreak(void) {             /* debris.c PreLampStreak = Driver 1's FUN_800430B8, byte for byte */
    uint32_t cnt = psx_mod_read_word(C366_COUNT), fc = psx_mod_read_word(C366_FRAME);
    if (cnt > 20u) cnt = 20u;
    for (uint32_t i = 0; i < 20u && cnt > 0u; i++) {
        uint32_t e = C366_KNOWN + 0x18u * i;
        if (psx_mod_read_byte(e + 0x16u) == 0u) {
            cnt--;
            psx_mod_write_word(e + 0x10u, psx_mod_read_word(C366_NEW + 4u * cnt));
            psx_mod_write_half(e + 0x14u, (uint16_t)(fc - 2u));
        }
    }
    for (uint32_t i = 0; i < 20u; i++) {
        psx_mod_write_word(C366_NEW + 4u * i, 0u);
        psx_mod_write_byte(C366_KNOWN + 0x18u * i + 0x16u, 0u);
    }
    psx_mod_write_word(C366_COUNT, 0u);
}
static int c366_find(uint32_t id) {                /* find_lamp_streak = FUN_8004315C */
    for (uint32_t i = 0; i < 20u; i++) {
        uint32_t e = C366_KNOWN + 0x18u * i;
        if (psx_mod_read_word(e + 0x10u) == id) { psx_mod_write_byte(e + 0x16u, 1u); return (int)i; }
    }
    uint32_t cnt = psx_mod_read_word(C366_COUNT);
    if (cnt < 20u) { psx_mod_write_word(C366_NEW + 4u * cnt, id); psx_mod_write_word(C366_COUNT, cnt + 1u); }
    return -1;
}
static int c366_active(void) { return c366_on() && c364_d2(); }
/* once per game frame at a fixed point of the frame (first DrawCar of the frame; vblank fallback after 3 frames without) */
static void c366_frame_point(int from_vblank) {
    if (from_vblank || !c366_active()) return;    /* only at DrawCar (in a level): never from the vblank (frontend RAM) */
    if (c380_on() && !s_chi_night) return;        /* C380 (#123, review C366-2): main.c 'if (gTimeOfDay == TIME_NIGHT) PreLampStreak()' */
    uint32_t fc = psx_mod_read_word(C366_FRAME);
    if (fc == s_c366_last) return;
    if (from_vblank && fc - s_c366_last < 3u && s_c366_last != 0xFFFFFFFFu) return;
    s_c366_last = fc;
    c366_prelampstreak();
}
/* Havana: FUN_80042EBC -> Driver 2's AddSmallStreetLight for kind 3 (SLIGHT01 = D2 SLIGHT1) */
static const C364W k_c366w[] = {
    { 0x80043030u, 0x24060190u, 0x87A6004Cu },   /* addiu a2, zero, 400        -> lh a2, 0x4C(sp)  (halo size) */
    { 0x8004303Cu, 0xA3A00043u, 0x00000000u },   /* sb zero, 0x43(sp)          -> nop             (cd from the hook) */
    { 0x80043084u, 0x24060050u, 0x87A6004Eu },   /* addiu a2, zero, 0x50       -> lh a2, 0x4E(sp)  (glow size) */
    { 0x8004308Cu, 0x24E79230u, 0x24E79170u },   /* a3 = lightref texture      -> light texture 0x800B9170 */
    { 0x80043090u, 0x2402008Cu, 0x2402002Du },   /* colour 140                 -> 45 (Driver 2's col1) */
    { 0x8004309Cu, 0x0C0128E6u, 0x0C0110A3u },   /* jal 0x8004A398 (reflection) -> jal 0x8004428C (ShowLight1) */
    { 0x80053134u, 0x08014C7Eu, 0x08014C95u },   /* kind 3 second call (same lamp) -> skip */
};
static int c366_havana(void) { return c366_active() && d2_city() == 1; }
static void c366_frame(void) {
    int want = c366_havana();
    if (want == s_c366_mode) {                        /* on: re-assert (a rewind / state load may restore old words) */
        if (want && !s_c366_bad) c364_words(k_c366w, (int)(sizeof k_c366w / sizeof k_c366w[0]), 1, &s_c366_bad, "C366");
        return;
    }
    if (c364_words(k_c366w, (int)(sizeof k_c366w / sizeof k_c366w[0]), want, &s_c366_bad, "C366 Havana lamps")) {
        s_c366_mode = want;
        fprintf(stdout, "driver.chicago: C366 Havana small street lights %s\n", want ? "on (Driver 2 AddSmallStreetLight)" : "off");
        fflush(stdout);
    }
}
/* C380 (#123, review C366-1): in Havana FUN_80042EBC's reflection call slot (0x8004309C) is Driver 2's ShowLight1 glow, so
 * the wet-road lamp reflection was gone (Driver 1: FUN_8004A398 from that slot; Driver 2's AddSmallStreetLight:
 * DisplayLightReflections(&v2, &col1, halo_size * 2, &lightref_texture), debris.c). The reflection is emitted here, from the
 * lamp's MapHeight entry (no third call slot without a cave): FUN_8004A398 reproduced on the runtime's GTE (Driver 2's
 * DisplayLightReflections is the same routine): wetness 0x80097424 > 9, v = the camera-relative ground point rotated by
 * the colour matrix (FUN_8002C564 = Apply_Inv_CameraMatrix: LCIR), TR = v, face_camera 0x800AF9C0, quad (-+size, 0) /
 * (-+size, z / 8 + 250), drawn only when SZ > 149, POLY_FT4 semi-transparent, colour >> 3, OT z >> 4, lightref texture
 * 0x800B9230. The ground y is the lamp object's own y (the guest's MapHeight result is not known yet at this entry; the
 * lamp stands on the ground). GTE state saved / restored. Host-only (M8: one jal more in a cave). */
static void c380_reflection(struct CPUState* cpu, int32_t vx, int32_t vy, int32_t vz, uint32_t col, int32_t size) {
    if ((int32_t)psx_mod_read_word(0x80097424u) <= 9) return;            /* wetness */
    uint32_t db = psx_mod_read_word(0x80097530u), ptr = psx_mod_read_word(db), otb = psx_mod_read_word(db + 4u), start = psx_mod_read_word(db + 8u);
    uint32_t phys = start & 0x1FFFFFFFu, bsz = (phys == 0xD8600u || phys == 0xF6600u) ? 0x1E000u : 0x50000u;
    if (ptr < start || ptr + 40u > start + bsz - 0x1000u) return;
    uint32_t gd[32], gc[32]; memcpy(gd, cpu->gte_data, sizeof gd); memcpy(gc, cpu->gte_ctrl, sizeof gc);
    uint64_t ts = cpu->gte_ts_done;
    cpu->gte_data[9] = (uint32_t)(int32_t)(int16_t)vx; cpu->gte_data[10] = (uint32_t)(int32_t)(int16_t)vy; cpu->gte_data[11] = (uint32_t)(int32_t)(int16_t)vz;
    cpu->gte_ts_done = 0;
    gte_execute(cpu, 0x4A4DE012u);                                        /* LCIR (FUN_8002C564) */
    int32_t tx = (int32_t)cpu->gte_data[25], ty = (int32_t)cpu->gte_data[26], tz = (int32_t)cpu->gte_data[27];
    cpu->gte_ctrl[5] = (uint32_t)tx; cpu->gte_ctrl[6] = (uint32_t)ty; cpu->gte_ctrl[7] = (uint32_t)tz;
    const uint32_t fc = 0x800AF9C0u;                                      /* face_camera */
    cpu->gte_ctrl[0] = psx_mod_read_word(fc); cpu->gte_ctrl[1] = psx_mod_read_word(fc + 4u); cpu->gte_ctrl[2] = psx_mod_read_word(fc + 8u);
    cpu->gte_ctrl[3] = psx_mod_read_word(fc + 12u); cpu->gte_ctrl[4] = (uint32_t)(int32_t)(int16_t)psx_mod_read_half(fc + 16u);
    cpu->gte_data[0] = (uint32_t)(uint16_t)(int16_t)(-size); cpu->gte_data[1] = 0u;
    gte_execute(cpu, 0x4A180001u);                                        /* RTPS */
    int32_t z = (int32_t)(cpu->gte_data[19] & 0xFFFFu);
    if (z > 0x95) {
        uint32_t xy0 = cpu->gte_data[14];
        int32_t h = (z >> 3) + 0xFA;
        cpu->gte_data[0] = (uint32_t)(uint16_t)(int16_t)size; cpu->gte_data[1] = 0u;
        cpu->gte_data[2] = (uint32_t)(uint16_t)(int16_t)(-size) | ((uint32_t)(uint16_t)(int16_t)h << 16); cpu->gte_data[3] = 0u;
        cpu->gte_data[4] = (uint32_t)(uint16_t)(int16_t)size | ((uint32_t)(uint16_t)(int16_t)h << 16); cpu->gte_data[5] = 0u;
        gte_execute(cpu, 0x4A280030u);                                    /* RTPT */
        const uint32_t tex = 0x800B9230u;                                 /* lightref_texture: uv0..uv3, tpage, clut */
        uint32_t c = (col >> 3) & 0xFFu;
        uint32_t slotp = otb + 4u * (uint32_t)(z >> 4), link = psx_mod_read_word(slotp);
        psx_mod_write_word(ptr + 4u, c | (c << 8) | (c << 16) | 0x2E000000u);
        psx_mod_write_word(ptr + 8u, xy0);
        psx_mod_write_word(ptr + 12u, psx_mod_read_half(tex) | ((uint32_t)psx_mod_read_half(tex + 10u) << 16));
        psx_mod_write_word(ptr + 16u, cpu->gte_data[12]);
        psx_mod_write_word(ptr + 20u, psx_mod_read_half(tex + 2u) | (((uint32_t)psx_mod_read_half(tex + 8u) | 0x20u) << 16));
        psx_mod_write_word(ptr + 24u, cpu->gte_data[13]);
        psx_mod_write_word(ptr + 28u, psx_mod_read_half(tex + 4u));
        psx_mod_write_word(ptr + 32u, cpu->gte_data[14]);
        psx_mod_write_word(ptr + 36u, psx_mod_read_half(tex + 6u));
        psx_mod_write_word(ptr, (9u << 24) | (link & 0xFFFFFFu));
        psx_mod_write_word(slotp, (link & 0xFF000000u) | (ptr & 0xFFFFFFu));
        psx_mod_write_word(db, ptr + 40u);
        if (c366_dbg()) { static uint32_t nr; if (nr++ < 20u) fprintf(stdout, "driver.chicago: C380 reflection v %d %d %d -> tr %d %d %d z %d xy0 %08x\n",
                                                                   (int)vx, (int)vy, (int)vz, (int)tx, (int)ty, (int)tz, (int)z, (unsigned)xy0); }
    }
    memcpy(cpu->gte_data, gd, sizeof gd); memcpy(cpu->gte_ctrl, gc, sizeof gc);
    cpu->gte_ts_done = ts;
}
/* MapHeight entry inside FUN_80042EBC (ra 0x80043028): sp = its frame, t0 = the lamp object */
static void c366_lamp_impl(struct CPUState* cpu) {
    if (s_c366_mode == 1 && c366_dbg()) {
        static uint32_t nr; uint32_t ra = cpu->gpr[31];
        if (ra >= 0x80042C00u && ra < 0x80043200u && nr++ < 12u)
            fprintf(stdout, "driver.chicago: C366RA %08x sp %08x t0 %08x\n", (unsigned)ra, (unsigned)cpu->gpr[29], (unsigned)cpu->gpr[8]);
    }
    if (s_c366_mode != 1 || cpu->gpr[31] != 0x80043028u) return;
    uint32_t sp = cpu->gpr[29], obj = cpu->gpr[8];
    psx_mod_write_half(sp + 0x4Cu, 400u); psx_mod_write_half(sp + 0x4Eu, 0u);   /* default = Driver 1's lamp (no glow) */
    psx_mod_write_byte(sp + 0x43u, 0u);
    {   uint32_t p = obj & 0x1FFFFFFFu;                                      /* main RAM or the cell object window 0x1F000000 */
        if ((p >= 0x200000u && (p < 0x1F000000u || p >= 0x1F800000u)) || (obj & 3u)) return; }
    int32_t camx = fr32(0x8008A8F0u), camy = fr32(0x8008A8F4u), camz = fr32(0x8008A8F8u);
    int32_t ox = fr32(obj), oy = fr32(obj + 4u), oz = fr32(obj + 8u);
    int32_t yoff = fr32(sp + 0x14u) - (oy - camy);
    int32_t k3y = (int16_t)(psx_mod_read_word(0x8005311Cu) & 0xFFFFu);       /* kind 3's y (switch_glow's Havana word) */
    if (yoff != k3y) {                                                       /* kind 2: Driver 1's AddLightEffect */
        psx_mod_write_half(sp + 0x4Cu, 400u); psx_mod_write_half(sp + 0x4Eu, 0u);
        psx_mod_write_byte(sp + 0x43u, 0u);
        if (c380_on())                                                       /* C380: Driver 1's own reflection (140, 0x50) */
            c380_reflection(cpu, fr32(sp + 0x20u), oy - camy, fr32(sp + 0x28u), 140u, 0x50);
        return;
    }
    /* Driver 2's offset (230, -1090, 0) x 1.32, rotated like AddSmallStreetLight / FUN_80042EBC by the quadrant */
    int32_t dx = c365_s(230), dy = c365_s(-1090), px, pz;
    switch ((psx_mod_read_byte(obj + 0xDu) >> 4) & 3u) {
        case 0: px = dx; pz = 0; break;
        case 1: px = 0; pz = -dx; break;
        case 2: px = -dx; pz = 0; break;
        default: px = 0; pz = dx; break;
    }
    psx_mod_write_word(sp + 0x10u, (uint32_t)(ox - camx + px));
    psx_mod_write_word(sp + 0x14u, (uint32_t)(oy - camy + dy));
    psx_mod_write_word(sp + 0x18u, (uint32_t)(oz - camz + pz));
    psx_mod_write_word(sp + 0x20u, (uint32_t)(ox - camx + px));             /* the reflection / MapHeight point */
    psx_mod_write_word(sp + 0x28u, (uint32_t)(oz - camz + pz));
    uint32_t col = 140u, size = c365_s(25), glow = c365_s(150);
    for (uint32_t i = 0; i < 4u; i++) {                                     /* damaged_lamp (Driver 1 table 0x800B8190) */
        uint32_t e = 0x800B8190u + 8u * i;
        if (psx_mod_read_word(e) != obj) continue;
        uint32_t dmg = psx_mod_read_byte(e + 4u);
        if (dmg > 2u) { size = glow = 0u; col = 0u; break; }
        s_c366_rng = s_c366_rng * 1103515245u + 12345u;
        col = (((s_c366_rng >> 16) & 0x3Fu) - (dmg * 32u - 90u)) & 0xFFu;   /* do flicker (render only: no guest rand) */
        break;
    }
    psx_mod_write_half(sp + 0x4Cu, (uint16_t)size);
    psx_mod_write_half(sp + 0x4Eu, (uint16_t)glow);
    psx_mod_write_byte(sp + 0x40u, (uint8_t)col); psx_mod_write_byte(sp + 0x41u, (uint8_t)col); psx_mod_write_byte(sp + 0x42u, (uint8_t)col);
    int idx = size ? c366_find(obj + (uint32_t)dx) : -1;
    psx_mod_write_word(0x80097464u, (uint32_t)idx);
    psx_mod_write_byte(sp + 0x43u, idx >= 0 ? 0x60u : 0u);
    /* C380: Driver 2's DisplayLightReflections(&v2, &col1, halo_size * 2 = 50 (x 1.32), &lightref_texture) under the lamp
     * head; colour = Driver 1's lamp reflection (140 -> 17 after FUN_8004A398's >> 3; Driver 2's col1 45 x wetness 7000 >> 16
     * = 4 would be all but invisible in Driver 1's routine), flicker colour for a damaged lamp */
    if (c380_on() && size)
        c380_reflection(cpu, ox - camx + px, oy - camy, oz - camz + pz, col == 140u ? 140u : col, c365_s(50));
    static int dbg = -1; static uint32_t nd;
    if (dbg < 0) dbg = c366_dbg();
    if (dbg && nd++ < 40u)
        fprintf(stdout, "driver.chicago: C366DBG obj %08x pos %d %d %d yang %u rel %d %d %d idx %d words %08x %08x\n", (unsigned)obj,
                (int)ox, (int)oy, (int)oz, (unsigned)psx_mod_read_byte(obj + 0xDu), (int)(ox - camx + px), (int)(oy - camy + dy),
                (int)(oz - camz + pz), idx, (unsigned)psx_mod_read_word(0x80043030u), (unsigned)psx_mod_read_word(0x8004309Cu));
}

/* ================================================= C364 =================================================
 * Driver 2's car lighting (REDRIVER2 cars.c ComputeCarLightingLevels / setupLightingMatrices / plotNewCarModel /
 * plotCarPolyGT3, draw.c day_vectors / day_colours): every GT3 / GT4 body polygon is gouraud-lit per vertex from the model's
 * point normals: GTE NCCT with the light matrix row 0 = InvertMatrix(car's 'where') x day_vectors[GameLevel], the colour
 * matrix column 0 = day_colours (3200), back colour 140 (x16), rgb = combointensity; the vertex colour is (r, g, r) (Driver 2
 * keeps r / g in the normal's pad). The bottom (FT3 / FT4 polygons) gets underIntensity = NCCS of (0, -4096, 0), the wheel
 * arches stay black. Driver 1 draws all of it with one flat colour (FUN_8003A45C -> FUN_8003DF94 / FUN_8003E244, colour word
 * 0x800971A0). Driver 1's car polygon records ARE Driver 2's CAR_POLY (vindices, nindices, clut_uv0, tpage_uv1, uv3_uv2,
 * originalindex; FUN_8003BDC8 = buildNewCarFromModel) and the clean models keep their point normals (MODEL +0x1C, Driver 1's
 * own env pass reads them), so the port is a drawer: while active, DrawCar's body call (0x8003B1C8 jal FUN_8003A45C) is a
 * nop and the DrawCarWheels entry (ra 0x8003AFCC, right after it; a1 = the body matrix, a2 = its translation, stack +0x10 =
 * the model slot) emits the body exactly like FUN_8003A45C (same groups, OT slots, palettes, damage UV offsets, GTE RTPT /
 * NCLIP / AVSZ3 / AVSZ4 on the runtime's GTE: the same screen coordinates and depths), but GT records become POLY_GT3 /
 * POLY_GT4 with Driver 2's vertex colours and FT records take underIntensity. 'where' = Driver 1's physics matrix (car + 4;
 * Driver 1's draw matrix = it with rows 0 / 2 negated = Driver 2's drawCarMat rule, handling.c).
 * Active by day in a Driver 2 city with C273's no-env word (K147 cave 0x8008A67C = addiu s0, zero, 0). Night: the PS1 Driver
 * 2 draws car bodies flat (plotCarPolyGT3nolight, (combointensity & 0xFCFCF0) >> 2 = 0x202020 ~ ours 0x242323, C132), so
 * night stays Driver 1's; CHI_C364_NIGHT=1 = REDRIVER2's PC night (per-vertex lit with night_vectors / night_colours / BK 48;
 * REDRIVER2 builds DYNAMIC_LIGHTING on PC and takes plotCarPolyGT3 there). CHI_C364=2 = test: the same drawer with Driver 1's
 * flat colours (must equal C364 off pixel for pixel). Host-only (M8: the guest drawer with GT prims + the light table; the
 * PS1 Driver 2 does exactly this in plotCarPolyGT3). */
/* C472 (3) (#165): the env (sky) strength at one vertex of a Driver 2-lit body polygon: Driver 1's strength ec (14) in full where
 * Driver 2's vertex light lc <= 96 (shaded side), falling linearly to a quarter at lc >= 144 (lit side: paint x lc / 128 is
 * already near white there; the full additive sky clipped those triangles into flat white plateaus). Grey colour word. */
static uint32_t c472_envcol(uint32_t ec, uint32_t lc) {
    int32_t w = 160 - (int32_t)lc;
    if (w > 64) w = 64;
    if (w < 16) w = 16;
    uint32_t e = (ec * (uint32_t)w + 32u) >> 6;
    return e | (e << 8) | (e << 16);
}
/* C488 (Infrastructure #174, user probe-54 feedback 18.11.: 'dark spots on cars in the Driver 2 maps ... it affects ANY car the
 * player drives. remove the visual difference between the logics of driver 1 and driver 2 for this specific issue. have it
 * work like it does in driver 1'; and 'Driver 2 traffic must look exactly like a normal Driver 2 ride'). For the car the
 * player drives a Driver 2 map differs from a Driver 1 map in exactly two places, both measured as dark patches (#174, user's
 * Rio car d1_la_m05_x with its snapshot damage, GP0 renders A/B at 4 headings: 20-32 % of the body pixels > 15 % darker than
 * the Driver 1 logic, each part alone 21-28 %):
 * (1) this drawer: by day it lights car 0 (and the own car left behind, car 24) with Driver 2's per-vertex light; on the coarse
 *     car meshes the normals turned away from day_vectors give gouraud blotches down to 70 / 128 of the flat colour, while
 *     every Driver 1 map draws the same car flat (FUN_8003A45C: one colour word 0x800971A0);
 * (2) the env sheen's picture (driver_chicago.c c273_vblank / c273r_words, C488 (2)): C273R reflects image 4 of the sky
 *     panorama (row 1), which in the Driver 2 skies is the horizon (Rio's mountains: the user's car reflected a dark Morro =
 *     dark mottled patches moving over the body; Las Vegas / Havana skylines) but open sky in the Driver 1 skies.
 * CHI_C488=1 (runtime, default OFF; test aid CHI_C488_ABFILE=path: acts only while that file exists; CHI_C488_LFILE /
 * CHI_C488_EFILE: one part only while that file exists): (1) cars 0 / 24 go through this drawer with Driver 1's flat colours
 * (= CHI_C364=2 = FUN_8003A45C pixel for pixel) and Driver 1's flat env prim (C320 / C472 strength); (2) the reflected sky =
 * row 0 (image 0, v base 0). Traffic keeps Driver 2's light (C364; far cars C496). Driver 1 maps untouched (GP0 frames
 * identical with the switch on). M8: the guest drawer takes the flat path for the player lists (one compare); (2) = 2 words. */
static int c488_on(void) {
    static int v = -1, ab_st = -1;
    static const char* ab;
    static uint32_t ab_vbl;
    if (v < 0) { const char* e = getenv("CHI_C488"); v = e && *e && *e != '0'; ab = getenv("CHI_C488_ABFILE"); }
    if (!v) return 0;
    if (ab && *ab) return ab_file_vbl(ab, &ab_vbl, &ab_st);
    return 1;
}
static int c364_mode_sw(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C364"); v = e && *e ? atoi(e) : 1; } return v; }   /* default 1 since #118's window */
static const C364W k_c364w[] = { { 0x8003B1C8u, 0x0C00E917u, 0x00000000u } };   /* jal FUN_8003A45C -> nop */
static int s_c364_bad, s_c364_mode = 0;
static uint32_t s_c364_drawn, s_c364_cars;
static int c364_want(void) {
    if (!c364_mode_sw() || !c364_d2()) return 0;
    if (s_chi_night && !c364_night_sw()) return 0;
    return 1;
}
static void c364_frame(void) {
    int want = c364_want();
    if (want == s_c364_mode) {                        /* on: re-assert (a rewind / state load may restore old words) */
        if (want && !s_c364_bad) c364_words(k_c364w, (int)(sizeof k_c364w / sizeof k_c364w[0]), 1, &s_c364_bad, "C364");
        return;
    }
    if (c364_words(k_c364w, 1, want, &s_c364_bad, "C364 car lighting")) {
        s_c364_mode = want;
        fprintf(stdout, "driver.chicago: C364 Driver 2 car lighting %s (mode %d)\n", want ? "on" : "off", c364_mode_sw());
        fflush(stdout);
    }
}
static inline int32_t c364_clamp(int64_t v, int32_t lo, int32_t hi) { return v < lo ? lo : v > hi ? hi : (int32_t)v; }
/* NCCS / NCCT for one normal with light row l, colour column c, back colour bk (x16), rgb: Driver 2's (r, g, r) */
static uint32_t c364_ncc(const int32_t l[3], int32_t nx, int32_t ny, int32_t nz, const int32_t c[3], int32_t bk, const uint32_t rgb[3]) {
    int32_t ir1 = c364_clamp(((int64_t)l[0] * nx + (int64_t)l[1] * ny + (int64_t)l[2] * nz) >> 12, 0, 0x7FFF);
    uint32_t o[3];
    for (int k = 0; k < 3; k++) {
        int32_t irk = c364_clamp(((int64_t)bk * 4096 + (int64_t)c[k] * ir1) >> 12, 0, 0x7FFF);
        o[k] = (uint32_t)c364_clamp(((int64_t)rgb[k] * irk) >> 12, 0, 255);
    }
    return o[0] | (o[1] << 8) | (o[0] << 16);
}
static int c364_ptr(uint32_t a) {                  /* main RAM or the 0x1F000000 window (cell objects / models live there) */
    uint32_t p = a & 0x1FFFFFFFu;
    return a && (p < 0x200000u || (p >= 0x1F000000u && p < 0x1F800000u));
}
static uint8_t s_c364_gt[8][128];                  /* per slot: bit i = original polygon i is GT3 / GT4 */
static uint32_t s_c364_gtkey[8];
static int c364_is_gt(uint32_t slot, uint32_t mdl, uint32_t idx) {
    uint32_t np = psx_mod_read_half(mdl + 0xEu), key = mdl ^ (np << 20);
    if (s_c364_gtkey[slot] != key) {               /* walk the model's polygon block once (Driver 1's size table 0x80089F1C) */
        memset(s_c364_gt[slot], 0, sizeof s_c364_gt[slot]);
        uint32_t p = psx_mod_read_word(mdl + 0x14u);
        for (uint32_t i = 0; i < np && i < 1024u; i++) {
            if (!c364_ptr(p)) break;
            uint32_t t = psx_mod_read_byte(p) & 0x1Fu, sz = psx_mod_read_word(0x80089F1Cu + 4u * t);
            if (t == 22u || t == 23u) s_c364_gt[slot][i >> 3] |= (uint8_t)(1u << (i & 7u));
            if (!sz || sz > 64u) break;
            p += sz;
        }
        s_c364_gtkey[slot] = key;
    }
    return idx < 1024u && (s_c364_gt[slot][idx >> 3] >> (idx & 7u)) & 1u;
}
static uint32_t s_c364_ncol[256];                  /* vertex colour per point normal */
/* C380 (#123, review #122 C364-1): 17 Driver 1 pack models carry no point normals (num_point_normals 0: d1_{miami,frisco,
 * la,ny}_m00..m02, interview m00 / m02, newtown m01 / m02, ny m09); #118's drawer then gave every body polygon
 * underIntensity (~45 % darker by day). Their GT records still carry normal indices (0..nv-9, as if the normals had been
 * stripped) and two models are FT only (la m00, ny m09). Fallback = Driver 2's own lighting with normals rebuilt from the
 * drawn vertices (Driver 2's point normals are smooth per-vertex normals): face normal (v1 - v0) x (v2 - v0) of the record's
 * first triangle (the sign Driver 2's stored normals use: offline 37 pack models with normals, median cos +0.93..+0.99),
 * summed per normal index (GT records: keeps the model's hard edges) and per vertex (FT records), normalised, then the same
 * NCCT; every non-arch polygon is lit (an FT-only model has no 'bottom' marker; downward faces come out at ~underIntensity
 * anyway). CHI_C380 (default ON since #123's window; =0 off). Host-only like C364 (M8: the same per-model normals offline into
 * the car packs = PS1-native data). */
static uint32_t s_c380_col[2][256];                /* [0] per normal index (GT records), [1] per vertex (FT records) */
static void c380_normals(uint32_t grp, uint32_t verts, uint32_t slot, uint32_t mdl, const int32_t l[3], const int32_t cc[3],
                         int32_t bk, const uint32_t rgb[3], int dbg_cmp, uint32_t nn_real, uint32_t nrm) {
    static const struct { uint8_t cnt, rec, quad; } g6[6] = {
        { 0x00, 0x04, 0 }, { 0x08, 0x0C, 1 }, { 0x10, 0x14, 0 }, { 0x18, 0x1C, 1 }, { 0x20, 0x24, 0 }, { 0x28, 0x2C, 1 } };
    double acc[2][256][3]; memset(acc, 0, sizeof acc);
    uint8_t used[2][256]; memset(used, 0, sizeof used);
    for (int gi = 0; gi < 6; gi++) {
        int32_t cnt = (int32_t)psx_mod_read_word(grp + g6[gi].cnt);
        uint32_t rec = psx_mod_read_word(grp + g6[gi].rec);
        if (cnt <= 0 || cnt > 700 || !c364_ptr(rec)) continue;
        for (int32_t r = 0; r < cnt; r++, rec += 24u) {
            uint32_t vi = psx_mod_read_word(rec), ni = psx_mod_read_word(rec + 4u), oi = psx_mod_read_word(rec + 20u);
            int32_t p[3][3];
            for (int k = 0; k < 3; k++) {
                uint32_t va = verts + 8u * ((vi >> (8 * k)) & 0xFFu);
                for (int c = 0; c < 3; c++) p[k][c] = (int16_t)psx_mod_read_half(va + 2u * (uint32_t)c);
            }
            double e1[3] = { p[1][0] - p[0][0], p[1][1] - p[0][1], p[1][2] - p[0][2] };
            double e2[3] = { p[2][0] - p[0][0], p[2][1] - p[0][1], p[2][2] - p[0][2] };
            double n[3] = { e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0] };
            int nv = g6[gi].quad ? 4 : 3;
            int gt = c364_is_gt(slot, mdl, oi);
            for (int k = 0; k < nv; k++) {
                uint32_t v = (vi >> (8 * k)) & 0xFFu, q = (ni >> (8 * k)) & 0xFFu;
                for (int c = 0; c < 3; c++) acc[1][v][c] += n[c];
                used[1][v] = 1;
                if (gt) { for (int c = 0; c < 3; c++) acc[0][q][c] += n[c]; used[0][q] = 1; }
            }
        }
    }
    double cs = 0; int ncs = 0;
    for (int t = 0; t < 2; t++)
        for (int i = 0; i < 256; i++) {
            if (!used[t][i]) { s_c380_col[t][i] = 0u; continue; }
            double len = sqrt(acc[t][i][0] * acc[t][i][0] + acc[t][i][1] * acc[t][i][1] + acc[t][i][2] * acc[t][i][2]);
            int32_t nx = 0, ny = -4096, nz = 0;
            if (len > 1e-6) {
                nx = (int32_t)lround(acc[t][i][0] * 4096.0 / len); ny = (int32_t)lround(acc[t][i][1] * 4096.0 / len);
                nz = (int32_t)lround(acc[t][i][2] * 4096.0 / len);
            }
            s_c380_col[t][i] = c364_ncc(l, nx, ny, nz, cc, bk, rgb);
            if (dbg_cmp && t == 0 && (uint32_t)i < nn_real && len > 1e-6) {   /* self-check on a model WITH normals */
                double sx = (int16_t)psx_mod_read_half(nrm + 8u * (uint32_t)i), sy = (int16_t)psx_mod_read_half(nrm + 8u * (uint32_t)i + 2u),
                       sz = (int16_t)psx_mod_read_half(nrm + 8u * (uint32_t)i + 4u), sl = sqrt(sx * sx + sy * sy + sz * sz);
                if (sl > 1e-6) { cs += (sx * nx + sy * ny + sz * nz) / (sl * 4096.0); ncs++; }
            }
        }
    if (dbg_cmp && ncs) {
        static uint32_t nlog;
        if (nlog++ < 24u) { fprintf(stdout, "driver.chicago: C380 normals self-check model %08x: %d normals, mean cos %.3f (rebuilt vs stored)\n",
                                    (unsigned)mdl, ncs, cs / ncs); fflush(stdout); }
    }
}
/* C870 (Infrastructure #371, user probe 78 snap 20261213-024359 'after a rewind the car's shine stops moving'): not the rewind.
 * Driver 1's env pass takes its UVs from the table 0x800AB454 that FUN_8003BA7C (called from DrawCar FUN_8003A698 at
 * 0x8003AEA4) fills once per frame, one u / v pair per POINT NORMAL of the model at *0x800A1AB0 (rotated by the car matrix^T,
 * u / v = (4096 - n) >> 7 + car x / z >> 8 & 63; C273R / C472 / C488 / C553 patch those words). The 17 Driver 1 pack models
 * without point normals (C380: d1_{miami,frisco,la,ny}_m00..m02, ...; the user's 1973 Ford Torino = d1_miami_m02_x) give a
 * loop count of 0 -> the table keeps whatever an earlier car / frame left -> a frozen reflection on that car, before and after
 * any rewind. CHI_C870=1 (runtime, default OFF): at DrawCar entry (own entry plugin; param_2 = 0 = the FUN_8003BA7C path)
 * when *0x800A1AB0 has no point normals, the table is filled from normals rebuilt per normal index (C380's face-normal sum
 * over slot 0's env lists + GT records, the model's own undamaged vertices like Driver 1's stored normals) with
 * FUN_8003BA7C's own rule, read from its current code words (scroll block 0x8003BAD8..BAF8 interpreted, neg / sra words
 * 0x8003BB68..BBA0 decoded; an unknown word -> hands off); the guest loop then writes nothing over it. Covers the C364
 * drawer (Driver 2 cities) and Driver 1's FUN_8003DF94 (Driver 1 cities). Host-only (M8: C380's offline point normals in
 * the car packs make Driver 1's own loop do this). */
static int c870_on(void) { static int v = -1; if (v < 0) v = c364_sw("CHI_C870"); return v; }
static int c870_scroll(uint32_t car, int32_t* s2, int32_t* s3) {   /* FUN_8003BA7C's scroll block, interpreted (C273R / C472 / C553 words) */
    static const uint32_t pc[6] = { 0x8003BAD8u, 0x8003BADCu, 0x8003BAE0u, 0x8003BAE4u, 0x8003BAECu, 0x8003BAF8u };
    int32_t r[32]; memset(r, 0, sizeof r);
    r[3] = (int32_t)psx_mod_read_word(0x8009B16Cu + 0x18Cu * car);   /* lw v1, 0xc8: car x */
    r[2] = (int32_t)psx_mod_read_word(0x8009B174u + 0x18Cu * car);   /* lw v0, 0xd0: car z */
    for (int i = 0; i < 6; i++) {
        uint32_t w = psx_mod_read_word(pc[i]), op = w >> 26, rs = (w >> 21) & 31u, rt = (w >> 16) & 31u, rd = (w >> 11) & 31u, sh = (w >> 6) & 31u;
        int32_t imm = (int16_t)(w & 0xFFFFu); uint32_t uimm = w & 0xFFFFu;
        int32_t a = r[rs], b = r[rt], o; uint32_t dst;
        if (op == 0u) {
            dst = rd;
            switch (w & 63u) {
            case 0x00: o = (int32_t)((uint32_t)b << sh); break;
            case 0x02: o = (int32_t)((uint32_t)b >> sh); break;
            case 0x03: o = b >> sh; break;
            case 0x21: o = (int32_t)((uint32_t)a + (uint32_t)b); break;
            case 0x23: o = (int32_t)((uint32_t)a - (uint32_t)b); break;
            case 0x24: o = a & b; break;
            case 0x25: o = a | b; break;
            case 0x26: o = a ^ b; break;
            default: return 0;
            }
        } else {
            dst = rt;
            if (op == 0x09u) o = (int32_t)((uint32_t)a + (uint32_t)imm);
            else if (op == 0x0Cu) o = (int32_t)((uint32_t)a & uimm);
            else if (op == 0x0Du) o = (int32_t)((uint32_t)a | uimm);
            else if (op == 0x0Eu) o = (int32_t)((uint32_t)a ^ uimm);
            else return 0;
        }
        if (dst) r[dst] = o;
    }
    *s2 = r[18]; *s3 = r[19];
    return 1;
}
static int c870_axis(uint32_t neg, uint32_t sa, uint32_t neg2, uint32_t sb, int32_t n, int32_t base, uint8_t* out) {   /* the 'v1 = -n; v0 = v1 + imm' words */
    uint32_t w0 = psx_mod_read_word(neg), w1 = psx_mod_read_word(sa), w2 = psx_mod_read_word(neg2), w3 = psx_mod_read_word(sb);
    if ((w0 >> 16) != 0x2462u || (w2 >> 16) != 0x2462u || (w1 & 0xFFFFF83Fu) != 0x00021003u || (w3 & 0xFFFFF83Fu) != 0x00021003u) return 0;
    int32_t v1 = -n, v0 = v1 + (int16_t)(w0 & 0xFFFFu);
    v0 = v0 >= 0 ? v0 >> ((w1 >> 6) & 31u) : (v1 + (int16_t)(w2 & 0xFFFFu)) >> ((w3 >> 6) & 31u);
    *out = (uint8_t)(v0 + base);
    return 1;
}
static void c870_envuv(uint32_t car, uint32_t envuv) {
    const uint32_t grp = 0x000A1078u, slot = 0u;           /* FUN_8003BA7C's model = slot 0 (c42m groups, as c364_body_impl) */
    uint32_t mdl = psx_mod_read_word(0x800A1AB0u), verts = c364_ptr(mdl) ? psx_mod_read_word(mdl + 0x10u) : 0u;
    if (!c364_ptr(verts)) return;
    static const struct { uint8_t cnt, rec, quad, env; } g6[6] = {
        { 0x00, 0x04, 0, 0 }, { 0x08, 0x0C, 1, 0 }, { 0x10, 0x14, 0, 0 }, { 0x18, 0x1C, 1, 0 }, { 0x20, 0x24, 0, 1 }, { 0x28, 0x2C, 1, 1 } };
    if (!c364_ptr(envuv)) return;
    if (psx_mod_read_half(mdl + 0xAu)) return;               /* FUN_8003BA7C's loop runs: Driver 1's table */
    int32_t s2, s3;
    if (!c870_scroll(car, &s2, &s3)) return;
    double acc[256][3]; uint8_t used[256]; int envn = 0;
    memset(acc, 0, sizeof acc); memset(used, 0, sizeof used);
    for (int gi = 0; gi < 6; gi++) {
        int32_t cnt = (int32_t)psx_mod_read_word(grp + g6[gi].cnt);
        uint32_t rec = psx_mod_read_word(grp + g6[gi].rec);
        if (cnt <= 0 || cnt > 700 || !c364_ptr(rec)) continue;
        if (g6[gi].env) envn += cnt;
        for (int32_t r = 0; r < cnt; r++, rec += 24u) {
            uint32_t vi = psx_mod_read_word(rec), ni = psx_mod_read_word(rec + 4u), oi = psx_mod_read_word(rec + 20u);
            if (!g6[gi].env && !c364_is_gt(slot, mdl, oi)) continue;
            int32_t p[3][3];
            for (int k = 0; k < 3; k++) {
                uint32_t va = verts + 8u * ((vi >> (8 * k)) & 0xFFu);
                for (int c = 0; c < 3; c++) p[k][c] = (int16_t)psx_mod_read_half(va + 2u * (uint32_t)c);
            }
            double e1[3] = { p[1][0] - p[0][0], p[1][1] - p[0][1], p[1][2] - p[0][2] };
            double e2[3] = { p[2][0] - p[0][0], p[2][1] - p[0][1], p[2][2] - p[0][2] };
            double n[3] = { e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0] };
            for (int k = 0; k < (g6[gi].quad ? 4 : 3); k++) {
                uint32_t q = (ni >> (8 * k)) & 0xFFu;
                for (int c = 0; c < 3; c++) acc[q][c] += n[c];
                used[q] = 1;
            }
        }
    }
    if (!envn) return;                                       /* slot 0 has no env lists: leave the table */
    int32_t m[9];
    uint32_t cb = 0x8009B0A8u + 0x18Cu * car;
    for (int k = 0; k < 9; k++) m[k] = (int16_t)psx_mod_read_half(cb + 2u * (uint32_t)k);
    static uint32_t nlog;
    int nw = 0;
    for (int i = 0; i < 256; i++) {
        if (!used[i]) continue;
        double len = sqrt(acc[i][0] * acc[i][0] + acc[i][1] * acc[i][1] + acc[i][2] * acc[i][2]);
        int32_t nx = 0, ny = -4096, nz = 0;
        if (len > 1e-6) { nx = (int32_t)lround(acc[i][0] * 4096.0 / len); ny = (int32_t)lround(acc[i][1] * 4096.0 / len); nz = (int32_t)lround(acc[i][2] * 4096.0 / len); }
        /* RTV0 with FUN_8004EB10's transpose of the car matrix: IR1 = row 0 of M^T = column 0 of M, IR3 = column 2 */
        int32_t ir1 = c364_clamp(((int64_t)m[0] * nx + (int64_t)m[3] * ny + (int64_t)m[6] * nz) >> 12, -0x8000, 0x7FFF);
        int32_t ir3 = c364_clamp(((int64_t)m[2] * nx + (int64_t)m[5] * ny + (int64_t)m[8] * nz) >> 12, -0x8000, 0x7FFF);
        uint8_t u, v;
        if (!c870_axis(0x8003BB68u, 0x8003BB70u, 0x8003BB74u, 0x8003BB78u, ir1, s3, &u)) return;
        if (!c870_axis(0x8003BB90u, 0x8003BB98u, 0x8003BB9Cu, 0x8003BBA0u, ir3, s2, &v)) return;
        psx_mod_write_half(envuv + 2u * (uint32_t)i, (uint16_t)(u | (v << 8)));
        nw++;
    }
    if (nlog++ < 4u) { fprintf(stdout, "driver.chicago: C870 car %u model %08x has no point normals: env UV table %08x filled from %d rebuilt normals (scroll %d / %d)\n",
                               (unsigned)car, (unsigned)mdl, (unsigned)envuv, nw, (int)s3, (int)s2); fflush(stdout); }
}
static void c870_check(uint32_t car, uint32_t mdl, uint32_t nn, uint32_t nrm, uint32_t envuv) {   /* test aid CHI_C870_CHECK=1 */
    static int v = -1; static uint32_t nlog;
    if (v < 0) v = c364_sw("CHI_C870_CHECK");
    if (!v || nlog >= 6u || !c364_ptr(envuv) || !c364_ptr(nrm) || psx_mod_read_word(0x800A1AB0u) != mdl) return;
    int32_t s2, s3, m[9];
    if (!c870_scroll(car, &s2, &s3)) return;
    uint32_t cb = 0x8009B0A8u + 0x18Cu * car;
    for (int k = 0; k < 9; k++) m[k] = (int16_t)psx_mod_read_half(cb + 2u * (uint32_t)k);
    uint32_t same = 0, diff = 0, off1 = 0;
    for (uint32_t i = 0; i < nn; i++) {
        int32_t nx = (int16_t)psx_mod_read_half(nrm + 8u * i), ny = (int16_t)psx_mod_read_half(nrm + 8u * i + 2u), nz = (int16_t)psx_mod_read_half(nrm + 8u * i + 4u);
        int32_t ir1 = c364_clamp(((int64_t)m[0] * nx + (int64_t)m[3] * ny + (int64_t)m[6] * nz) >> 12, -0x8000, 0x7FFF);
        int32_t ir3 = c364_clamp(((int64_t)m[2] * nx + (int64_t)m[5] * ny + (int64_t)m[8] * nz) >> 12, -0x8000, 0x7FFF);
        uint8_t u, w;
        if (!c870_axis(0x8003BB68u, 0x8003BB70u, 0x8003BB74u, 0x8003BB78u, ir1, s3, &u) || !c870_axis(0x8003BB90u, 0x8003BB98u, 0x8003BB9Cu, 0x8003BBA0u, ir3, s2, &w)) return;
        uint8_t tu = psx_mod_read_byte(envuv + 2u * i), tv = psx_mod_read_byte(envuv + 2u * i + 1u);
        if (tu == u && tv == w) same++; else { diff++; if (abs((int)tu - (int)u) <= 1 && abs((int)tv - (int)w) <= 1) off1++; }
    }
    nlog++;
    fprintf(stdout, "driver.chicago: C870 check car %u model %08x: %u of %u table pairs = c870's rule (%u differ, %u of them by 1)\n",
            (unsigned)car, (unsigned)mdl, (unsigned)same, (unsigned)nn, (unsigned)diff, (unsigned)off1);
    fflush(stdout);
}
static void c870_drawcar_entry(struct CPUState* cpu, uint32_t address) {   /* C870: DrawCar FUN_8003A698 (car a0, param_2 a1) */
    if (address != 0x8003A698u || !c870_on() || cpu->gpr[5] != 0u || cpu->gpr[4] > 24u || !psx_mod_game_started()) return;
    c870_envuv(cpu->gpr[4], 0x800AB454u);                  /* FUN_8003BA7C(car, 0x800AB454) at 0x8003AEA4 */
}
PSX_MOD_CONSTRUCTOR(c870_register) { psx_mod_register_function_entry_plugin("driver.c870", 0x8003A698u, c870_drawcar_entry); }
static void c364_body_impl(struct CPUState* cpu) {
    if (s_c364_mode != 1) return;
    static int dbg = -1; static uint32_t nd;
    if (dbg < 0) dbg = c364_sw("CHI_C364_DEBUG");
    if (dbg && nd < 8u) { nd++; fprintf(stdout, "driver.chicago: C364DBG ra %08x a0 %08x a1 %08x a2 %08x sp %08x arg5 %08x\n", (unsigned)cpu->gpr[31],
        (unsigned)cpu->gpr[4], (unsigned)cpu->gpr[5], (unsigned)cpu->gpr[6], (unsigned)cpu->gpr[29], (unsigned)psx_mod_read_word(cpu->gpr[29] + 0x10u)); }
    if (cpu->gpr[31] != 0x8003AFCCu) return;
    uint32_t sp = cpu->gpr[29], car = cpu->gpr[4], slot = psx_mod_read_word(sp + 0x10u) & 7u;
    if (slot > 5u) return;
    /* c42m (six resident models): the groups live at 0x000A1078 + 0x3C x slot (the original exe: 0x800AF5B0 x 4) */
    uint32_t grp = 0x000A1078u + 0x3Cu * slot, mtx = cpu->gpr[5], trv = cpu->gpr[6];
    uint32_t verts = psx_mod_read_word(grp + 0x38u), mdl = psx_mod_read_word(0x800A1AB0u + 4u * slot);
    if (car > 24u || !c364_ptr(verts) || !c364_ptr(mdl)) {
        if (dbg && nd < 16u) { nd++; fprintf(stdout, "driver.chicago: C364DBG car %u slot %u verts %08x mdl %08x\n", (unsigned)car, (unsigned)slot, (unsigned)verts, (unsigned)mdl); }
        return;
    }
    if (psx_mod_read_word(0x80096978u)) return;   /* Driver 1's special case: the body is not linked */
    int c393 = c393_on() && car == 0u;
    if (c393) chi_c204_body_begin(car);          /* C393 (#123): the taken car's C273T swap + palette word for this draw */
    int lit = c364_mode_sw() != 2 && !((car == 0u || car == 24u) && c488_on() && c488_part('l'));   /* C488 (#174): the player's car = Driver 1's flat light */
    /* ---- Driver 2's lighting: light row = where^T x vector (>> 12), per point normal */
    int night = s_chi_night != 0;
    int city = d2_city();
    static const int32_t dayv[4][3] = { { -3132, 2520, 783 }, { -3132, 2520, 783 }, { -2364, 2364, 2364 }, { -3132, 2520, 783 } };
    static const int32_t nightv[4][3] = { { 3132, 2520, 783 }, { 3132, 2520, 783 }, { -2364, 2364, -2364 }, { 3132, 2520, 783 } };
    const int32_t* L = night ? nightv[city & 3] : dayv[city & 3];
    int32_t cc[3] = { 3200, 3200, 3200 }, bk = 140 * 16;
    if (night) { cc[0] = 880; cc[1] = 880; cc[2] = 905; bk = 48 * 16; }
    uint32_t cw = psx_mod_read_word(0x800971A0u) & 0xFFFFFFu;
    uint32_t rgb[3] = { cw & 0xFFu, (cw >> 8) & 0xFFu, (cw >> 16) & 0xFFu };
    uint32_t cb = 0x8009B0A4u + 0x18Cu * car + 4u;
    int32_t m[9];
    for (int k = 0; k < 9; k++) m[k] = (int16_t)psx_mod_read_half(cb + 2u * (uint32_t)k);
    int32_t l[3];
    for (int i = 0; i < 3; i++) l[i] = c364_clamp(((int64_t)m[0 * 3 + i] * L[0] + (int64_t)m[1 * 3 + i] * L[1] + (int64_t)m[2 * 3 + i] * L[2]) >> 12, -0x8000, 0x7FFF);
    uint32_t nn = psx_mod_read_half(mdl + 0xAu), nrm = psx_mod_read_word(mdl + 0x1Cu);
    if (nn > 256u || !c364_ptr(nrm)) nn = 0u;
    for (uint32_t i = 0; i < nn; i++) {
        int32_t nx = (int16_t)psx_mod_read_half(nrm + 8u * i), ny = (int16_t)psx_mod_read_half(nrm + 8u * i + 2u), nz = (int16_t)psx_mod_read_half(nrm + 8u * i + 4u);
        s_c364_ncol[i] = c364_ncc(l, nx, ny, nz, cc, bk, rgb);
    }
    uint32_t under = c364_ncc(l, 0, -4096, 0, cc, bk, rgb);
    /* C380 (#123): no point normals -> normals rebuilt from the drawn vertices (see c380_normals); dbg: self-check */
    int rebuilt = lit && nn == 0u && c380_on();
    if (rebuilt) c380_normals(grp, verts, slot, mdl, l, cc, bk, rgb, 0, 0u, 0u);
    else if (lit && nn && c380_on() && dbg) c380_normals(grp, verts, slot, mdl, l, cc, bk, rgb, 1, nn, nrm);
    /* ---- the context of FUN_8003A45C */
    uint32_t db = psx_mod_read_word(0x80097530u), ptr = psx_mod_read_word(db), otb = psx_mod_read_word(db + 4u), start = psx_mod_read_word(db + 8u);
    uint32_t phys = start & 0x1FFFFFFFu, size = (phys == 0xD8600u || phys == 0xF6600u) ? 0x1E000u : 0x50000u, limit = start + size - 0x1000u;
    uint32_t ti = psx_mod_read_word(0x800974B4u);
    {   uint32_t w = psx_mod_read_word(0x8003A474u);                         /* C273R: 'addiu a0, zero, 126' = its sky page */
        if ((w & 0xFFFF0000u) == 0x24040000u) ti = w & 0xFFFFu; }
    uint32_t tpw = ((uint32_t)psx_mod_read_half(0x80086F30u + 2u * ti) | 0x20u) << 16;    /* ctx[4]: the env pass' tpage */
    uint32_t clw = (uint32_t)psx_mod_read_half(0x80087030u + 64u * ti) << 16;            /* ctx[5]: its CLUT */
    /* K147 cave (0x8008A678): the player lists' env pass s0 = 1 unless the CLUT is 0x043C; C273 / C273R set the word */
    int envp = psx_mod_read_word(0x8008A67Cu) == 0x24100001u && (clw >> 16) != 0x043Cu;
    uint32_t envuv = psx_mod_read_word(0x1F800038u), envcol = 0x800BC7ACu;   /* FUN_8003BA7C's UV table, sp+0x34 colours */
    if (envp && nn) c870_check(car, mdl, nn, nrm, envuv);                              /* C870 (#371) test aid (CHI_C870_CHECK=1) */
    int c472 = c472_on();                                                   /* C472 (#165): gouraud env strength (driver_chicago.c) */
    uint32_t nearcull = psx_mod_read_word(0x80093390u);                    /* exe c66 (NEARCULL, gp - 0x33E0) */
    uint32_t pal_base = 0x800BE9FCu, uvoff = psx_mod_read_word(0x800972F0u), p5pal = psx_mod_read_word(0x80096990u);
    /* GTE: the body's matrix / translation, everything restored afterwards */
    uint32_t gd[32], gc[32]; memcpy(gd, cpu->gte_data, sizeof gd); memcpy(gc, cpu->gte_ctrl, sizeof gc);
    uint64_t ts = cpu->gte_ts_done;
    cpu->gte_ctrl[0] = psx_mod_read_word(mtx); cpu->gte_ctrl[1] = psx_mod_read_word(mtx + 4u); cpu->gte_ctrl[2] = psx_mod_read_word(mtx + 8u);
    cpu->gte_ctrl[3] = psx_mod_read_word(mtx + 12u); cpu->gte_ctrl[4] = (uint32_t)(int32_t)(int16_t)psx_mod_read_half(mtx + 16u);
    cpu->gte_ctrl[5] = psx_mod_read_word(trv); cpu->gte_ctrl[6] = psx_mod_read_word(trv + 4u); cpu->gte_ctrl[7] = psx_mod_read_word(trv + 8u);
    /* groups: count / records offsets in the 0x3C block, OT offset, colour, quad, palette */
    static const struct { uint8_t cnt, rec; uint8_t quad, pal, arch; } g[7] = {
        { 0x30, 0x34, 0, 0, 1 }, { 0x00, 0x04, 0, 0, 0 }, { 0x08, 0x0C, 1, 0, 0 }, { 0x10, 0x14, 0, 1, 0 },
        { 0x18, 0x1C, 1, 1, 0 }, { 0x20, 0x24, 0, 0, 0 }, { 0x28, 0x2C, 1, 0, 0 } };
    int full = 0, drawn = 0, nrec = 0, nnear = 0, nback = 0;
    for (int gi = 0; gi < 7 && !full; gi++) {
        int32_t cnt = (int32_t)psx_mod_read_word(grp + g[gi].cnt);
        uint32_t rec = psx_mod_read_word(grp + g[gi].rec);
        if (cnt <= 0 || cnt > 700 || !c364_ptr(rec)) continue;
        nrec += cnt;
        uint32_t otoff = g[gi].arch ? 0x70u : 0x20u;
        if ((gi == 1 || gi == 2) && slot == 0u && psx_mod_read_word(0x800970ECu))   /* FUN_8003A45C: group 0x000A1078 in mode 0x800970EC */
            otoff = 4u * psx_mod_read_word(0x80096A3Cu);
        uint32_t ot = otb + otoff, colour = g[gi].arch ? 0u : cw;
        uint32_t palt = 0u;
        if (g[gi].pal && p5pal) palt = p5pal == 1u ? pal_base + 0x10u : pal_base + (p5pal - 2u) * 4u;
        for (int32_t r = 0; r < cnt; r++, rec += 24u) {
            uint32_t vi = psx_mod_read_word(rec), ni = psx_mod_read_word(rec + 4u);
            uint32_t w2 = psx_mod_read_word(rec + 8u), w3 = psx_mod_read_word(rec + 12u), w4 = psx_mod_read_word(rec + 16u);
            uint32_t oi = psx_mod_read_word(rec + 20u);
            uint32_t va = verts + 8u * (vi & 0xFFu), vb = verts + 8u * ((vi >> 8) & 0xFFu), vc = verts + 8u * ((vi >> 16) & 0xFFu);
            cpu->gte_data[0] = psx_mod_read_word(va); cpu->gte_data[1] = (uint32_t)(int32_t)(int16_t)psx_mod_read_half(va + 4u);
            cpu->gte_data[2] = psx_mod_read_word(vb); cpu->gte_data[3] = (uint32_t)(int32_t)(int16_t)psx_mod_read_half(vb + 4u);
            cpu->gte_data[4] = psx_mod_read_word(vc); cpu->gte_data[5] = (uint32_t)(int32_t)(int16_t)psx_mod_read_half(vc + 4u);
            cpu->gte_ts_done = 0;
            gte_execute(cpu, 0x4A280030u);         /* RTPT */
            if ((int32_t)(cpu->gte_ctrl[31] & nearcull) < 0) { nnear++; continue; }   /* C66: the RTPT FLAG x NEARCULL rejects it */
            gte_execute(cpu, 0x4B400006u);         /* NCLIP */
            if ((chi_c642_mirr() ? -(int32_t)cpu->gte_data[24] : (int32_t)cpu->gte_data[24]) < 0) { nback++; continue; }   /* #215 C642: MIRROR flips the winding */
            uint32_t xy0 = cpu->gte_data[12], xy1 = cpu->gte_data[13], xy2 = cpu->gte_data[14], xy3 = 0u;
            if (g[gi].quad) {
                uint32_t vd = verts + 8u * (vi >> 24);
                cpu->gte_data[0] = psx_mod_read_word(vd); cpu->gte_data[1] = (uint32_t)(int32_t)(int16_t)psx_mod_read_half(vd + 4u);
                gte_execute(cpu, 0x4A180001u);     /* RTPS */
                xy3 = cpu->gte_data[14];
                gte_execute(cpu, 0x4B68002Eu);     /* AVSZ4 */
            } else gte_execute(cpu, 0x4B58002Du);  /* AVSZ3 */
            int32_t otz = (int32_t)(cpu->gte_data[7] & 0xFFFFu);
            if (palt) w2 = (w2 & 0xFFFFu) | (psx_mod_read_word(palt + 4u * (uint32_t)((int32_t)w2 >> 16)) << 16);
            uint32_t off = psx_mod_read_byte(uvoff + oi);
            if (off) { w2 += off; w3 += off; w4 += g[gi].quad ? off * 0x10001u : off; }
            int gt = lit && !g[gi].arch && (rebuilt || (nn && (g[gi].pal || gi >= 5 || c364_is_gt(slot, mdl, oi))));
            uint32_t col = colour;
            if (lit && !g[gi].arch && !gt) col = under & 0xFFFFFFu;
            uint32_t words = g[gi].quad ? (gt ? 13u : 10u) : (gt ? 10u : 8u);
            int env = envp && gi >= 5;                 /* the player's lists: Driver 1's env prim first (FUN_8003DF94 param_6) */
            int genv = env && gt && c472;              /* C472 (3): gouraud env prim, strength per vertex from Driver 2's light */
            if (ptr + 4u * words + (env ? 52u : 0u) > limit) { full = 1; break; }
            uint32_t slotp = ot + 4u * (uint32_t)(otz >> 1), link = psx_mod_read_word(slotp);
            if (genv) {
                uint32_t e = ptr, ec = psx_mod_read_byte(envcol + oi), n4[4] = { ni & 0xFFu, (ni >> 8) & 0xFFu, (ni >> 16) & 0xFFu, ni >> 24 };
                uint32_t uv[4], ev[4], nv = g[gi].quad ? 4u : 3u;
                for (uint32_t k = 0; k < 4u; k++) {
                    uv[k] = psx_mod_read_half(envuv + 2u * n4[k]);
                    uint32_t lc = rebuilt ? 128u : (n4[k] < nn ? (s_c364_ncol[n4[k]] & 0xFFu) : 128u);
                    ev[k] = c472_envcol(ec, lc);
                }
                psx_mod_write_word(e + 4u, ev[0] | (g[gi].quad ? 0x3E000000u : 0x36000000u));
                psx_mod_write_word(e + 8u, xy0);  psx_mod_write_word(e + 12u, uv[0] | clw);
                psx_mod_write_word(e + 16u, ev[1]); psx_mod_write_word(e + 20u, xy1); psx_mod_write_word(e + 24u, uv[1] | tpw);
                psx_mod_write_word(e + 28u, ev[2]); psx_mod_write_word(e + 32u, xy2); psx_mod_write_word(e + 36u, uv[2]);
                uint32_t ew = 10u;
                if (nv == 4u) { psx_mod_write_word(e + 40u, ev[3]); psx_mod_write_word(e + 44u, xy3); psx_mod_write_word(e + 48u, uv[3]); ew = 13u; }
                psx_mod_write_word(e, ((ew - 1u) << 24) | (link & 0xFFFFFFu));
                psx_mod_write_word(slotp, (link & 0xFF000000u) | (e & 0xFFFFFFu));
                link = psx_mod_read_word(slotp);
                ptr += 4u * ew;
            } else if (env) {
                uint32_t e = ptr, ec = psx_mod_read_byte(envcol + oi), n4[4] = { ni & 0xFFu, (ni >> 8) & 0xFFu, (ni >> 16) & 0xFFu, ni >> 24 };
                uint32_t uv[4];
                for (int k = 0; k < 4; k++) uv[k] = psx_mod_read_half(envuv + 2u * n4[k]);
                psx_mod_write_word(e + 4u, ec | (ec << 8) | (ec << 16) | (g[gi].quad ? 0x2E000000u : 0x26000000u));
                psx_mod_write_word(e + 8u, xy0);  psx_mod_write_word(e + 12u, uv[0] | clw);
                psx_mod_write_word(e + 16u, xy1); psx_mod_write_word(e + 20u, uv[1] | tpw);
                psx_mod_write_word(e + 24u, xy2); psx_mod_write_word(e + 28u, uv[2]);
                uint32_t ew = 8u;
                if (g[gi].quad) { psx_mod_write_word(e + 32u, xy3); psx_mod_write_word(e + 36u, uv[3]); ew = 10u; }
                psx_mod_write_word(e, ((ew - 1u) << 24) | (link & 0xFFFFFFu));
                psx_mod_write_word(slotp, (link & 0xFF000000u) | (e & 0xFFFFFFu));
                link = psx_mod_read_word(slotp);
                ptr += 4u * ew;
            }
            uint32_t c[4] = { col, col, col, col };
            if (gt) {
                uint32_t n4[4] = { ni & 0xFFu, (ni >> 8) & 0xFFu, (ni >> 16) & 0xFFu, ni >> 24 };
                if (rebuilt) {                      /* C380: GT record -> its normal index, FT record -> its vertex */
                    int isgt = c364_is_gt(slot, mdl, oi);
                    for (int k = 0; k < 4; k++) {
                        uint32_t v = (vi >> (8 * k)) & 0xFFu;
                        uint32_t cv = isgt ? s_c380_col[0][n4[k]] : 0u;
                        c[k] = cv ? cv : (s_c380_col[1][v] ? s_c380_col[1][v] : under & 0xFFFFFFu);
                    }
                } else
                for (int k = 0; k < 4; k++) c[k] = n4[k] < nn ? s_c364_ncol[n4[k]] : col;
            }
            uint32_t q = ptr;
            if (!g[gi].quad && !gt) {              /* POLY_FT3 = Driver 1 */
                psx_mod_write_word(q + 4u, col | 0x24000000u);
                psx_mod_write_word(q + 8u, xy0);  psx_mod_write_word(q + 12u, w2);
                psx_mod_write_word(q + 16u, xy1); psx_mod_write_word(q + 20u, w3);
                psx_mod_write_word(q + 24u, xy2); psx_mod_write_word(q + 28u, w4);
            } else if (g[gi].quad && !gt) {        /* POLY_FT4 = Driver 1 */
                psx_mod_write_word(q + 4u, col | 0x2C000000u);
                psx_mod_write_word(q + 8u, xy0);  psx_mod_write_word(q + 12u, w2);
                psx_mod_write_word(q + 16u, xy1); psx_mod_write_word(q + 20u, w3);
                psx_mod_write_word(q + 24u, xy2); psx_mod_write_word(q + 28u, w4);
                psx_mod_write_word(q + 32u, xy3); psx_mod_write_word(q + 36u, w4 >> 16);
            } else if (!g[gi].quad) {              /* POLY_GT3 (Driver 2 plotCarPolyGT3) */
                psx_mod_write_word(q + 4u, c[0] | 0x34000000u); psx_mod_write_word(q + 8u, xy0);  psx_mod_write_word(q + 12u, w2);
                psx_mod_write_word(q + 16u, c[1]);              psx_mod_write_word(q + 20u, xy1); psx_mod_write_word(q + 24u, w3);
                psx_mod_write_word(q + 28u, c[2]);              psx_mod_write_word(q + 32u, xy2); psx_mod_write_word(q + 36u, w4);
            } else {                               /* POLY_GT4 (the GT4 pair of Driver 2, one primitive here) */
                psx_mod_write_word(q + 4u, c[0] | 0x3C000000u); psx_mod_write_word(q + 8u, xy0);  psx_mod_write_word(q + 12u, w2);
                psx_mod_write_word(q + 16u, c[1]);              psx_mod_write_word(q + 20u, xy1); psx_mod_write_word(q + 24u, w3);
                psx_mod_write_word(q + 28u, c[2]);              psx_mod_write_word(q + 32u, xy2); psx_mod_write_word(q + 36u, w4);
                psx_mod_write_word(q + 40u, c[3]);              psx_mod_write_word(q + 44u, xy3); psx_mod_write_word(q + 48u, w4 >> 16);
            }
            psx_mod_write_word(q, ((words - 1u) << 24) | (link & 0xFFFFFFu));
            psx_mod_write_word(slotp, (link & 0xFF000000u) | (q & 0xFFFFFFu));
            ptr += 4u * words;
            drawn++;
        }
    }
    psx_mod_write_word(db, ptr);
    memcpy(cpu->gte_data, gd, sizeof gd); memcpy(cpu->gte_ctrl, gc, sizeof gc);
    cpu->gte_ts_done = ts;
    if (c393) chi_c204_body_end(car);
    s_c364_drawn += (uint32_t)drawn; s_c364_cars++;
    static uint32_t told;
    if (++told % 600u == 1u || full) {
        fprintf(stdout, "driver.chicago: C364 car %u slot %u: %d polygons of %d (near %d back %d grp %08x cnt %d) (normals %u, light %d %d %d, rgb %06x, under %06x, env %d k147 %08x clut %04x uv %08x)%s\n",
                (unsigned)car, (unsigned)slot, drawn, nrec, nnear, nback, (unsigned)grp, (int)psx_mod_read_word(grp), (unsigned)nn, (int)l[0], (int)l[1], (int)l[2], (unsigned)cw, (unsigned)(under & 0xFFFFFFu), envp, (unsigned)psx_mod_read_word(0x8008A67Cu), (unsigned)(clw >> 16), (unsigned)envuv,
                full ? " BUFFER FULL" : "");
        fflush(stdout);
    }
}

/* ============================================ C496 far cars ============================================
 * C496 (Infrastructure #174, user probe-54 feedback 18.11.: 'close cars look shadowed on the textures, far ones lighter'): by day
 * in a Driver 2 city C364 lights the NEAR body of every traffic car with Driver 2's per-vertex light (body average ~0.85 x the
 * flat colour, shaded sides 70 / 128), but Driver 1 draws a FAR car (DrawCar 0x8003AB94 -> FUN_8002E230, the low model through
 * the world polygon handlers: GT3 0x80037EF8 / GT4 0x8003811C, palettised 0x80038DA4 / 0x800390C8) with the flat colour word
 * 0x800971A0 on every vertex: the car brightens where it switches to the low model. Driver 2 lights both (REDRIVER2 cars.c
 * DrawCar: ComputeCarLightingLevels(cp, 0) on gCarLowModelPtr's point normals, then plotNewCarModel on NewLowCarModel). Port
 * (CHI_C496=1, runtime, default OFF; test aid CHI_C496_ABFILE): at FUN_8002E230's entry from DrawCar's far branch (ra 0x8003AB9C)
 * for a traffic car (not cars 0 / 24: the player's car keeps Driver 1's flat light, C488) whose low model holds only FT3 / FT4
 * (type 20 / 21: Driver 2's bottom), GT3 / GT4 (22 / 23: body) and F3 (0: the black wheel arches) with point normals (Driver 2's
 * low models: 26-56 normals), the textured polygons are drawn here exactly like FUN_8002E230 + the handlers (camera x car
 * matrix, RTPS per vertex, SZ >> 3, NCLIP > 0, CLUT from 0x80087030 or for GT the car palette table 0x800BE9FC when
 * 0x80096990 > 1, tpage 0x80086F30, OT slot = SZ average / 3 or / 4, quads in the handlers' vertex order 0 1 3 2) but GT
 * vertices take Driver 2's colour of their normal (the near body's NCCT) and FT records underIntensity (plotCarPolyFT3); the
 * guest call gets a copy of the model with only its F3 arches (its own handlers draw them, palettised table too), 0x800972F0
 * advances by the rest. Night: off with C364 (PS1 Driver 2 draws flat).
 * M8: the guest handlers read a per-normal colour table instead of 0x800971A0 (a small cave per GT handler). */
static int c496_on(void) {
    static int v = -1, ab_st = -1;
    static const char* ab;
    static uint32_t ab_vbl;
    if (v < 0) { const char* e = getenv("CHI_C496"); v = e && *e && *e != '0'; ab = getenv("CHI_C496_ABFILE"); }
    if (!v) return 0;
    if (ab && *ab) return ab_file_vbl(ab, &ab_vbl, &ab_st);
    return 1;
}
static uint32_t s_c496_cars, s_c496_polys;
static uint32_t s_c496_key[8];                           /* the far models copied so far (c496_far) */
void chi_c907_c496(void) { memset(s_c496_key, 0, sizeof s_c496_key); }   /* C907: a fitted slot: copy them again */
static int c496_far(struct CPUState* cpu) {
    if (cpu->gpr[31] != 0x8003AB9Cu || s_c364_mode != 1 || !c496_on() || cpu->gpr[7] != 0u) return 0;
    {   static int dbg = -1; static uint32_t nd;
        if (dbg < 0) dbg = c364_sw("CHI_C496_DEBUG");
        if (dbg && nd < 12u) { nd++; fprintf(stdout, "driver.chicago: C496DBG a0 %08x a1 %08x a2 %08x nv %u np %u nn %u\n", (unsigned)cpu->gpr[4], (unsigned)cpu->gpr[5], (unsigned)cpu->gpr[6],
            c364_ptr(cpu->gpr[4]) ? (unsigned)psx_mod_read_half(cpu->gpr[4] + 0xCu) : 0u, c364_ptr(cpu->gpr[4]) ? (unsigned)psx_mod_read_half(cpu->gpr[4] + 0xEu) : 0u,
            c364_ptr(cpu->gpr[4]) ? (unsigned)psx_mod_read_half(cpu->gpr[4] + 0xAu) : 0u); fflush(stdout); } }
    uint32_t mdl = cpu->gpr[4], mtx = cpu->gpr[5], trv = cpu->gpr[6];
    uint32_t mp = mtx & 0x1FFFFFFFu;                     /* DrawCar passes 0x000AF6A0 + 32 x car (lui 0xb, no kseg0) */
    if (mp < 0xAF6A0u || (mp - 0xAF6A0u) % 32u) return 0;
    uint32_t car = (mp - 0xAF6A0u) / 32u;
    if (car == 0u || car >= 24u || !c364_ptr(mdl) || !c364_ptr(trv)) return 0;
    uint32_t nv = psx_mod_read_half(mdl + 0xCu), np = psx_mod_read_half(mdl + 0xEu), nn = psx_mod_read_half(mdl + 0xAu);
    uint32_t verts = psx_mod_read_word(mdl + 0x10u), polys = psx_mod_read_word(mdl + 0x14u), nrm = psx_mod_read_word(mdl + 0x1Cu);
    static uint32_t told;
    if (!nv || nv > 256u || !np || np > 512u || !c364_ptr(verts) || !c364_ptr(polys)) return 0;
    if (!nn || nn > 256u || !c364_ptr(nrm)) {
        if (told++ < 4u) { fprintf(stdout, "driver.chicago: C496 far car %u: low model %08x has no point normals (%u): Driver 1's draw\n", (unsigned)car, (unsigned)mdl, (unsigned)nn); fflush(stdout); }
        return 0;
    }
    for (uint32_t i = 0, p = polys; i < np; i++) {      /* FT3 / FT4 / GT3 / GT4 only (Driver 2's low models): else the guest */
        uint32_t t = psx_mod_read_byte(p) & 31u;
        if (t == 0u) { p += 8u; continue; }              /* F3 = Driver 2's black wheel arches (plotCarPolyB3): left to the guest */
        if (t < 20u || t > 23u) {
            if (told++ < 4u) {
                char hs[200]; int o = 0;
                for (uint32_t j = 0, q = polys; j < np && j < 48u && o < 180; j++) {
                    uint32_t tj = psx_mod_read_byte(q) & 31u, sj = psx_mod_read_word(0x80089F1Cu + 4u * tj);
                    o += snprintf(hs + o, sizeof hs - (size_t)o, "%u,", (unsigned)tj); q += sj ? sj : 4u;
                }
                fprintf(stdout, "driver.chicago: C496 far car %u: polygon %u type %u in the low model (types %s): Driver 1's draw\n", (unsigned)car, (unsigned)i, (unsigned)t, hs);
                fflush(stdout);
            }
            return 0;
        }
        p += t >= 22u ? 24u : 20u;
    }
    /* the guest call gets a copy of the model whose polygon list holds only the F3 arches (type 0): FUN_8002E230 projects the
     * same vertices and its own F3 handlers draw them exactly (0x80035BC8 / palettised 0x80036FB4) */
    static uint32_t* const key_m = s_c496_key; static uint32_t key_np[8], arch_m[8], k_next;
    uint32_t am = 0;
    for (int k = 0; k < 8; k++) if (key_m[k] == mdl && key_np[k] == np) { am = arch_m[k]; break; }
    if (!am) {
        uint32_t n0 = 0;
        for (uint32_t i = 0, p = polys; i < np; i++) { uint32_t t = psx_mod_read_byte(p) & 31u; if (!t) n0++; p += t ? (t >= 22u ? 24u : 20u) : 8u; }
        uint32_t k = k_next++ & 7u;
        if (!arch_m[k] || psx_mod_read_half(arch_m[k] + 0x3Cu) < n0) {
            uint32_t m = psx_mod_alloc_guest_memory(0x40u + 8u * (n0 > 64u ? n0 : 64u), 16u);
            if (!m) return 0;
            arch_m[k] = m; psx_mod_write_half(m + 0x3Cu, (uint16_t)(n0 > 64u ? n0 : 64u));
        }
        am = arch_m[k];
        for (uint32_t o = 0; o < 0x20u; o += 4u) psx_mod_write_word(am + o, psx_mod_read_word(mdl + o));
        psx_mod_write_half(am + 0xEu, (uint16_t)n0); psx_mod_write_word(am + 0x14u, am + 0x40u);
        uint32_t q = am + 0x40u;
        for (uint32_t i = 0, p = polys; i < np; i++) {
            uint32_t t = psx_mod_read_byte(p) & 31u;
            if (!t) { psx_mod_write_word(q, psx_mod_read_word(p)); psx_mod_write_word(q + 4u, psx_mod_read_word(p + 4u)); q += 8u; p += 8u; }
            else p += t >= 22u ? 24u : 20u;
        }
        key_m[k] = mdl; key_np[k] = np;
    }
    /* Driver 2's light per point normal (as c364_body_impl: where^T x day vector, day_colours, BK 140, rgb = the colour word) */
    int city = d2_city();
    static const int32_t dayv[4][3] = { { -3132, 2520, 783 }, { -3132, 2520, 783 }, { -2364, 2364, 2364 }, { -3132, 2520, 783 } };
    const int32_t* L = dayv[city & 3];
    int32_t cc[3] = { 3200, 3200, 3200 }, bk = 140 * 16;
    uint32_t cw = psx_mod_read_word(0x800971A0u) & 0xFFFFFFu;
    uint32_t rgb[3] = { cw & 0xFFu, (cw >> 8) & 0xFFu, (cw >> 16) & 0xFFu };
    uint32_t cb = 0x8009B0A4u + 0x18Cu * car + 4u;
    int32_t m9[9], l[3];
    for (int k = 0; k < 9; k++) m9[k] = (int16_t)psx_mod_read_half(cb + 2u * (uint32_t)k);
    for (int i = 0; i < 3; i++) l[i] = c364_clamp(((int64_t)m9[0 * 3 + i] * L[0] + (int64_t)m9[1 * 3 + i] * L[1] + (int64_t)m9[2 * 3 + i] * L[2]) >> 12, -0x8000, 0x7FFF);
    static uint32_t ncol[256];
    for (uint32_t i = 0; i < nn; i++) {
        int32_t nx = (int16_t)psx_mod_read_half(nrm + 8u * i), ny = (int16_t)psx_mod_read_half(nrm + 8u * i + 2u), nz = (int16_t)psx_mod_read_half(nrm + 8u * i + 4u);
        ncol[i] = c364_ncc(l, nx, ny, nz, cc, bk, rgb);
    }
    uint32_t under = c364_ncc(l, 0, -4096, 0, cc, bk, rgb);   /* Driver 2's bottom (plotCarPolyFT3): FT records */
    /* FUN_8002E230's transform: rot = camera 0x800BBE84 x car matrix (MulMatrix0), trans = *a2 */
    int32_t a[9], b[9], r[9];
    for (int k = 0; k < 9; k++) { a[k] = (int16_t)psx_mod_read_half(0x800BBE84u + 2u * (uint32_t)k); b[k] = (int16_t)psx_mod_read_half(mtx + 2u * (uint32_t)k); }
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++)
            r[3 * i + j] = (int32_t)(((int64_t)a[3 * i] * b[j] + (int64_t)a[3 * i + 1] * b[3 + j] + (int64_t)a[3 * i + 2] * b[6 + j]) >> 12);
    uint32_t gd[32], gc[32]; memcpy(gd, cpu->gte_data, sizeof gd); memcpy(gc, cpu->gte_ctrl, sizeof gc);
    uint64_t ts = cpu->gte_ts_done;
    cpu->gte_ctrl[0] = (uint32_t)(uint16_t)r[0] | ((uint32_t)(uint16_t)r[1] << 16); cpu->gte_ctrl[1] = (uint32_t)(uint16_t)r[2] | ((uint32_t)(uint16_t)r[3] << 16);
    cpu->gte_ctrl[2] = (uint32_t)(uint16_t)r[4] | ((uint32_t)(uint16_t)r[5] << 16); cpu->gte_ctrl[3] = (uint32_t)(uint16_t)r[6] | ((uint32_t)(uint16_t)r[7] << 16);
    cpu->gte_ctrl[4] = (uint32_t)(int32_t)(int16_t)r[8];
    cpu->gte_ctrl[5] = psx_mod_read_word(trv); cpu->gte_ctrl[6] = psx_mod_read_word(trv + 4u); cpu->gte_ctrl[7] = psx_mod_read_word(trv + 8u);
    static uint32_t sxy[256]; static int32_t sz[256];
    for (uint32_t i = 0; i < nv; i++) {
        uint32_t va = verts + 8u * i;
        cpu->gte_data[0] = psx_mod_read_word(va); cpu->gte_data[1] = (uint32_t)(int32_t)(int16_t)psx_mod_read_half(va + 4u);
        cpu->gte_ts_done = 0;
        gte_execute(cpu, 0x4A180001u);                  /* RTPS */
        sxy[i] = cpu->gte_data[14];
        sz[i] = (int16_t)(uint16_t)(((cpu->gte_data[19] & 0xFFFFu) >> 3));   /* SZ >> 3 (+ a3 = 0), stored as a halfword */
    }
    uint32_t db = psx_mod_read_word(0x80097530u), ptr = psx_mod_read_word(db), otb = psx_mod_read_word(db + 4u), start = psx_mod_read_word(db + 8u);
    uint32_t phys = start & 0x1FFFFFFFu, size = (phys == 0xD8600u || phys == 0xF6600u) ? 0x1E000u : 0x50000u, limit = start + size - 0x1000u;
    uint32_t p5 = psx_mod_read_word(0x80096990u), first = psx_mod_read_word(0x800975CCu);
    int drawn = 0;
    for (uint32_t i = 0, p = polys; i < np; i++) {
        uint32_t ty = psx_mod_read_byte(p) & 31u, rec = p;
        if (ty == 0u) { p += 8u; continue; }             /* the arches: drawn by the guest (its F3 handlers, both tables) */
        p += ty >= 22u ? 24u : 20u;
        uint32_t quad = ty == 21u || ty == 23u, gt = ty >= 22u;
        uint32_t page = psx_mod_read_byte(rec + 1u), tex = psx_mod_read_half(rec + 2u);
        uint32_t v[4] = { psx_mod_read_byte(rec + 4u), psx_mod_read_byte(rec + 5u), psx_mod_read_byte(rec + 6u), psx_mod_read_byte(rec + 7u) };
        if (v[0] >= nv || v[1] >= nv || v[2] >= nv || (quad && v[3] >= nv)) continue;
        cpu->gte_data[12] = sxy[v[0]]; cpu->gte_data[13] = sxy[v[1]]; cpu->gte_data[14] = sxy[v[2]];
        gte_execute(cpu, 0x4B400006u);                  /* NCLIP (FUN_8007B1E8) */
        if ((chi_c642_mirr() ? -(int32_t)cpu->gte_data[24] : (int32_t)cpu->gte_data[24]) <= 0) continue;   /* #215 C642: MIRROR flips the winding */
        uint32_t words = gt ? (quad ? 13u : 10u) : (quad ? 10u : 8u);
        if (ptr + 4u * words > limit) break;
        uint32_t clut;                                   /* GT handlers: the car palette when 0x80096990 > 1; FT: the texture's */
        if (!gt || p5 == 0u || p5 == 1u) clut = psx_mod_read_half(0x80087030u + 64u * page + 2u * tex);
        else clut = psx_mod_read_half(0x800BE9FCu + 600u * (page - first) + 20u * tex + 4u * p5 - 8u);
        uint32_t tp = psx_mod_read_half(0x80086F30u + 2u * page);
        uint32_t uo = gt ? 12u : 8u;                     /* UV block: GT +12, FT +8 */
        uint32_t uv0 = psx_mod_read_half(rec + uo), uv1 = psx_mod_read_half(rec + uo + 2u), uv2 = psx_mod_read_half(rec + uo + 4u), uv3 = psx_mod_read_half(rec + uo + 6u);
        uint32_t c[4];
        if (gt) {
            uint32_t n4[4] = { psx_mod_read_byte(rec + 8u), psx_mod_read_byte(rec + 9u), psx_mod_read_byte(rec + 10u), psx_mod_read_byte(rec + 11u) };
            for (int k = 0; k < 4; k++) c[k] = n4[k] < nn ? ncol[n4[k]] : cw;
        } else for (int k = 0; k < 4; k++) c[k] = under & 0xFFFFFFu;
        int32_t z, s3 = sz[v[0]] + sz[v[1]] + sz[v[2]];
        if (quad) { int32_t s4 = s3 + sz[v[3]]; z = (s4 < 0 ? s4 + 3 : s4) >> 2; }
        else z = (int32_t)(((int64_t)s3 * 0x55555556LL) >> 32) - (s3 >> 31);
        if (z <= 0) continue;
        uint32_t q = ptr;
        if (gt && !quad) {
            psx_mod_write_word(q + 4u, c[0] | 0x34000000u); psx_mod_write_word(q + 8u, sxy[v[0]]);  psx_mod_write_word(q + 12u, uv0 | (clut << 16));
            psx_mod_write_word(q + 16u, c[1]);              psx_mod_write_word(q + 20u, sxy[v[1]]); psx_mod_write_word(q + 24u, uv1 | (tp << 16));
            psx_mod_write_word(q + 28u, c[2]);              psx_mod_write_word(q + 32u, sxy[v[2]]); psx_mod_write_word(q + 36u, uv2);
        } else if (gt) {                                 /* the handler's vertex order 0, 1, 3, 2 */
            psx_mod_write_word(q + 4u, c[0] | 0x3C000000u); psx_mod_write_word(q + 8u, sxy[v[0]]);  psx_mod_write_word(q + 12u, uv0 | (clut << 16));
            psx_mod_write_word(q + 16u, c[1]);              psx_mod_write_word(q + 20u, sxy[v[1]]); psx_mod_write_word(q + 24u, uv1 | (tp << 16));
            psx_mod_write_word(q + 28u, c[3]);              psx_mod_write_word(q + 32u, sxy[v[3]]); psx_mod_write_word(q + 36u, uv3);
            psx_mod_write_word(q + 40u, c[2]);              psx_mod_write_word(q + 44u, sxy[v[2]]); psx_mod_write_word(q + 48u, uv2);
        } else if (!quad) {                              /* POLY_FT3 (handler 0x80036490) */
            psx_mod_write_word(q + 4u, c[0] | 0x24000000u); psx_mod_write_word(q + 8u, sxy[v[0]]);  psx_mod_write_word(q + 12u, uv0 | (clut << 16));
            psx_mod_write_word(q + 16u, sxy[v[1]]);         psx_mod_write_word(q + 20u, uv1 | (tp << 16));
            psx_mod_write_word(q + 24u, sxy[v[2]]);         psx_mod_write_word(q + 28u, uv2);
        } else {                                         /* POLY_FT4 (handler 0x80036724): 0, 1, 3, 2 */
            psx_mod_write_word(q + 4u, c[0] | 0x2C000000u); psx_mod_write_word(q + 8u, sxy[v[0]]);  psx_mod_write_word(q + 12u, uv0 | (clut << 16));
            psx_mod_write_word(q + 16u, sxy[v[1]]);         psx_mod_write_word(q + 20u, uv1 | (tp << 16));
            psx_mod_write_word(q + 24u, sxy[v[3]]);         psx_mod_write_word(q + 28u, uv3);
            psx_mod_write_word(q + 32u, sxy[v[2]]);         psx_mod_write_word(q + 36u, uv2);
        }
        uint32_t slotp = otb + 4u * (uint32_t)z, link = psx_mod_read_word(slotp);
        psx_mod_write_word(q, ((words - 1u) << 24) | (link & 0xFFFFFFu));
        psx_mod_write_word(slotp, (link & 0xFF000000u) | (q & 0xFFFFFFu));
        ptr += 4u * words;
        drawn++;
    }
    psx_mod_write_word(db, ptr);
    psx_mod_write_word(0x800972F0u, psx_mod_read_word(0x800972F0u) + np - psx_mod_read_half(am + 0xEu));   /* + 1 per polygon (the guest adds its arches) */
    memcpy(cpu->gte_data, gd, sizeof gd); memcpy(cpu->gte_ctrl, gc, sizeof gc);
    cpu->gte_ts_done = ts;
    cpu->gpr[4] = am;
    s_c496_cars++; s_c496_polys += (uint32_t)drawn;
    if (s_c496_cars % 2000u == 1u) {
        fprintf(stdout, "driver.chicago: C496 far car %u: %d of %u polygons lit (normals %u, verts %u, pal %u, rgb %06x)\n",
                (unsigned)car, drawn, (unsigned)np, (unsigned)nn, (unsigned)nv, (unsigned)p5, (unsigned)cw);
        fflush(stdout);
    }
    return 1;
}

/* ============================================ C380 sky guard ============================================
 * Review #122 C367-1: a package whose SKY.BIN has C367's three-row layout (CHI_C367_SKYB) with a level whose dome does not
 * (or the other way round) draws a scrambled sky. build_package (CHI_C380=1) takes a city's layout from its packaged levels
 * and writes <city assets>/c367_skyb.bin (b"C367" + u32: 1 = skyline B layout). Here, at every D2-city level, the dome
 * models 0..3 (model table 0..3, DrawSkyDome) are compared with that marker:
 *  - level skyline-B dome, package old layout: every polygon gets the old panorama's piece and v range for the same band
 *    fraction (convert.sky_skyb cut the bands at the old panorama's v 12 / 61 / 108, so this IS the old skyline A look);
 *  - level old dome, package skyline-B layout: the old quads take C76D pieces of the three-row sky (band 0 -> clouds row
 *    v 0..26, band 1 -> skyline A row 0..21, band 2 -> skyline A row 21..41, C295 mirrors -> skyline A flipped): skyline A,
 *    approximately (no polygon can be added in RAM);
 *  - no marker (a package from before C380): nothing (logged once).
 * Signature of the skyline-B dome = a cap polygon (byte 1 = 0x80..0x83, its four v = 0); after a rewrite it is gone, so the
 * guard is idempotent and a reloaded level is caught again. Host-only (PS1 path: build_package's rule = no mismatch). */
static int s_c380_skyb_live;                       /* the running level: skyline-B dome + skyline-B sky (c380_sky_halve) */
static int s_c380_mark[4] = { -2, -2, -2, -2 };     /* per D2 city: -2 not read, -1 no marker, 0 / 1 layout */
static int c380_sky_marker(int city) {
    if (city < 0 || city > 3) return -1;
    if (s_c380_mark[city] == -2) {
        FILE* f = fopen(apath("c367_skyb.bin"), "rb");
        unsigned char b[8]; s_c380_mark[city] = -1;
        if (f) { if (fread(b, 1, 8, f) == 8 && !memcmp(b, "C367", 4)) s_c380_mark[city] = b[4] ? 1 : 0; fclose(f); }
        fprintf(stdout, "driver.chicago: C380 sky marker %s: %s\n", s_d2c[city].name,
                s_c380_mark[city] < 0 ? "none (package before C380: guard idle)" : s_c380_mark[city] ? "skyline B layout" : "old layout");
        fflush(stdout);
    }
    return s_c380_mark[city];
}
static int c380_dome_poly(uint32_t mdl, uint32_t k, uint32_t* p) {
    uint32_t np = psx_mod_read_half(mdl + 0xEu), pb = psx_mod_read_word(mdl + 0x14u);
    if (k >= np || np > 64u || !c364_ptr(pb)) return 0;
    *p = pb + 20u * k;
    return (psx_mod_read_byte(*p) & 31u) == 5u;
}
static void c380_sky_guard(void) {
    static uint32_t n; static uint32_t lastkey;
    int city = d2_city();
    if (city < 0 || !c364_in_level() || !s_slot_enabled) return;
    uint32_t m0 = psx_mod_read_word(MODEL_TABLE_ADDR), p0 = 0u;
    if (!c364_ptr(m0) || !c380_dome_poly(m0, 0u, &p0)) return;
    uint32_t key = m0 ^ (psx_mod_read_word(p0 + 8u) * 2654435761u) ^ psx_mod_read_word(p0);
    if (key == lastkey && (n++ & 63u)) return;                     /* rescan on a change or every 64 calls */
    lastkey = key;
    int mark = c380_sky_marker(city);
    if (mark < 0) return;
    int skyb = 0, old = 0;
    for (uint32_t i = 0; i < 4u; i++) {
        uint32_t mdl = psx_mod_read_word(MODEL_TABLE_ADDR + 4u * i), p;
        if (!c364_ptr(mdl)) return;
        for (uint32_t k = 0; c380_dome_poly(mdl, k, &p); k++) {
            uint32_t b1 = psx_mod_read_byte(p + 1u);
            if (b1 >= 0x80u && b1 <= 0x83u && !psx_mod_read_byte(p + 9u) && !psx_mod_read_byte(p + 11u) && !psx_mod_read_byte(p + 13u) && !psx_mod_read_byte(p + 15u)) skyb = 1;
            if (b1 < 0x80u) old = 1;
        }
    }
    s_c380_skyb_live = skyb && mark == 1;
    int fixed = 0;
    if (skyb && mark == 0) {                                       /* skyline-B dome, old sky: back to the old panorama */
        for (uint32_t i = 0; i < 4u; i++) {
            uint32_t mdl = psx_mod_read_word(MODEL_TABLE_ADDR + 4u * i), p;
            for (uint32_t k = 0; c380_dome_poly(mdl, k, &p); k++) {
                uint32_t b1 = psx_mod_read_byte(p + 1u);
                if (b1 < 0x80u) continue;
                uint32_t pc = b1 & 0x7Fu, row = pc / 4u, col = pc % 4u;
                if (row > 2u) continue;
                int vt = (int)psx_mod_read_byte(p + 9u) - 42 * (int)row, vb = (int)psx_mod_read_byte(p + 13u) - 42 * (int)row;
                int band = -1, t = 0, b = 0;                        /* old v within the band's 42-texel piece */
                if (row == 0u && vt == 0 && vb == 0) { band = 0; t = 0; b = 12; }          /* cap */
                else if (row == 0u && vt == 0 && vb == 26) { band = 0; t = 12; b = 41; }   /* clouds, upper */
                else if (row == 0u && vt == 26 && vb == 41) { band = 1; t = 0; b = 19; }   /* clouds, lower */
                else if (row > 0u && vt == 0 && vb == 21) { band = 1; t = 19; b = 41; }    /* skyline, upper */
                else if (row > 0u && vt == 21 && vb == 41) { band = 2; t = 0; b = 24; }    /* skyline, lower */
                else if (row > 0u && vt == 41 && vb == 21) { band = 2; t = 24; b = 41; }   /* reflection */
                else if (row > 0u && vt == 41 && vb == 0) { band = 2; t = 41; b = 0; }     /* C295 mirror (old: 125..84) */
                if (band < 0) continue;
                uint32_t v0 = 42u * (uint32_t)band + (uint32_t)t, v1 = 42u * (uint32_t)band + (uint32_t)b;
                psx_mod_write_byte(p + 1u, (uint8_t)(0x80u | (4u * (uint32_t)band + col)));
                psx_mod_write_byte(p + 9u, (uint8_t)v0); psx_mod_write_byte(p + 11u, (uint8_t)v0);
                psx_mod_write_byte(p + 13u, (uint8_t)v1); psx_mod_write_byte(p + 15u, (uint8_t)v1);
                fixed++;
            }
        }
        fprintf(stdout, "driver.chicago: C380 sky guard %s: level dome = skyline-B layout, package sky = old layout -> %d dome "
                        "polygons rewritten (skyline A)\n", s_d2c[city].name, fixed);
    } else if (old && !skyb && mark == 1) {                        /* old dome, three-row sky: skyline A, approximately */
        for (uint32_t i = 0; i < 4u; i++) {
            uint32_t mdl = psx_mod_read_word(MODEL_TABLE_ADDR + 4u * i), p;
            for (uint32_t k = 0; c380_dome_poly(mdl, k, &p); k++) {
                uint32_t b1 = psx_mod_read_byte(p + 1u), pc;
                int mir = 0;
                if (b1 < 0x80u) { if (k >= 12u) continue; pc = psx_mod_read_byte(0x8008AA8Cu + 12u * i + k); }
                else { pc = b1 & 0x7Fu; mir = 1; if (pc < 8u || pc > 11u) continue; }   /* C295 mirrors: pieces 8..11 */
                if (pc > 11u) continue;
                uint32_t band = pc / 4u, col = pc % 4u, row, t, b;
                if (mir) { row = 1u; t = 41u; b = 0u; }
                else if (band == 0u) { row = 0u; t = 0u; b = 26u; }
                else if (band == 1u) { row = 1u; t = 0u; b = 21u; }
                else { row = 1u; t = 21u; b = 41u; }
                uint32_t u0 = 64u * col, u1 = u0 + 63u, v0 = 42u * row + t, v1 = 42u * row + b;
                psx_mod_write_byte(p + 1u, (uint8_t)(0x80u | (4u * row + col)));
                psx_mod_write_byte(p + 8u, (uint8_t)u0);  psx_mod_write_byte(p + 9u, (uint8_t)v0);
                psx_mod_write_byte(p + 10u, (uint8_t)u1); psx_mod_write_byte(p + 11u, (uint8_t)v0);
                psx_mod_write_byte(p + 12u, (uint8_t)u0); psx_mod_write_byte(p + 13u, (uint8_t)v1);
                psx_mod_write_byte(p + 14u, (uint8_t)u1); psx_mod_write_byte(p + 15u, (uint8_t)v1);
                fixed++;
            }
        }
        fprintf(stdout, "driver.chicago: C380 sky guard %s: level dome = old layout, package sky = skyline-B layout -> %d dome "
                        "polygons rewritten (skyline A, approximate)\n", s_d2c[city].name, fixed);
    }
    if (fixed) { fflush(stdout); lastkey = 0u; }
}

/* C380 (#123, review C367-2 'skyline B ~1.5x taller than REDRIVER2's, hard B/A edge'): measured, our skyline band IS
 * Driver 2's geometry (Havana malecon +45, GP0 frame of the dome: the skyline rows span 72 px of 240 at H 256 with the camera
 * matrix's x row x 1.6 = Driver 2's 64 x 50 degree view; Driver 2's BASE1..4 band 12..-4 degrees + sky_y_offset -17 = 76 px).
 * What made it read taller: Driver 2 draws the reflection bands at HALF the sky colour (sky.c PlotHorizonMDL: red / green /
 * blue / 2 for the last 8 polygons), ours at full brightness, so the towers' mirror image below the horizon doubled them.
 * Here, at FUN_8002A084's entry (DrawSkyDome ran right before it, FUN_00025748), the dome's FT4s are walked back from the
 * primitive pointer (behind DrawSkyDome's fill TILE) and every one whose texture runs upward on screen (the flipped
 * reflection quads of C367's layout and C295's mirrors) gets half its colour. Only on a skyline-B dome with a skyline-B sky
 * (C380 guard state); the old layout bakes its reflection into the art (left as approved). Host-only (M8: a colour byte per
 * dome polygon in the C76D branch). */
/* C601 (Infrastructure #200, user probe 56 F12: 'Havana: driving towards the shore the lower half of the background goes from
 * dark to bright; it must stay dark'): the walk below stopped at the first FT4 of another texture page. Near the shore the
 * far sea planes (C554 SEA, 5 FT4s, page 10) are queued after the dome and before FUN_8002A084, so the walk met them first and
 * halved nothing: the reflection band jumped to full brightness. CHI_C601=1 (default OFF): every FT4 run back to the first
 * non-FT4 is collected; the dome = the first run (from the end) of >= 8 quads of one texture page that holds at least one
 * reflection quad (texture running upward on screen). What follows the dome are add-on quads (Havana's far sea planes: 5-11
 * quads of page 10, never upward), what precedes it belongs to other models; only the dome run is halved.
 * Host-only like C380. CHI_C601_DEBUG=1: one log line per 120 game frames (walked / dome run / halved). */
static int c601_on(void) { static int v = -1; if (v < 0) v = c364_sw("CHI_C601"); return v; }
static void c601_sky_halve(uint32_t p, uint32_t start) {
    uint32_t q0[192]; uint32_t tps[192]; int n = 0;
    while (n < 192 && p >= start + 40u) {
        uint32_t q = p - 40u;
        if ((psx_mod_read_word(q) >> 24) != 9u || (psx_mod_read_byte(q + 7u) & 0xFCu) != 0x2Cu) break;
        q0[n] = q; tps[n] = psx_mod_read_half(q + 22u) & 0x1FFu; n++; p = q;
    }
    int best = -1, blen = 0;
    for (int i = 0; i < n; ) {
        int j = i, up = 0;
        while (j < n && tps[j] == tps[i]) {
            uint32_t q = q0[j];
            int32_t v0 = psx_mod_read_byte(q + 13u), v2 = psx_mod_read_byte(q + 29u);
            int32_t y0 = (int16_t)psx_mod_read_half(q + 10u), y2 = (int16_t)psx_mod_read_half(q + 26u);
            if ((v2 - v0) * (y2 - y0) < 0) up++;
            j++;
        }
        if (j - i >= 8 && up > 0) { blen = j - i; best = i; break; }
        i = j;
    }
    int halved = 0;
    for (int i = best; best >= 0 && i < best + blen; i++) {
        uint32_t q = q0[i];
        int32_t v0 = psx_mod_read_byte(q + 13u), v2 = psx_mod_read_byte(q + 29u);
        int32_t y0 = (int16_t)psx_mod_read_half(q + 10u), y2 = (int16_t)psx_mod_read_half(q + 26u);
        if ((v2 - v0) * (y2 - y0) < 0) {
            uint32_t c = psx_mod_read_word(q + 4u);
            psx_mod_write_word(q + 4u, (c & 0xFF000000u) | ((c >> 1) & 0x007F7F7Fu));
            halved++;
        }
    }
    static int dbg = -1; if (dbg < 0) dbg = c364_sw("CHI_C601_DEBUG");
    static uint32_t k;
    if (dbg && (k++ % 120u) == 0u) {
        fprintf(stdout, "driver.chicago: C601 sky: %d FT4 walked, dome run %d (tpage %u, starts %d back), %d reflection quads halved\n",
                n, blen, best >= 0 ? (unsigned)tps[best] : 0u, best, halved);
        fflush(stdout);
    }
}
/* C725 (Infrastructure #270 29.11., user probe 64 'Havana: the distant bottom half of the sky is darker in one direction and
 * not in another; it depends on where you look'): C380 / C601 halve Driver 2's reflection band (sky.c PlotHorizonMDL: colour
 * / 2 for the last 8 polygons of each dome quadrant) by walking BACK from the primitive pointer at FUN_8002A084's entry, and
 * that walk stops at the first packet that is not an FT4. Depending on the view direction other packets sit between the dome
 * and that point (Havana's page-8 shore / sea quads incl. FT3s; in missions also the ped drawer FUN_8005DB30, which
 * FUN_00025748 runs between DrawSkyDome and FUN_8002A084) -> the walk never reaches the dome -> the band under the skyline is
 * drawn at full brightness in some directions and at half in others (GPU frames at the malecon, Take a Ride: reflection quads
 * at 128 at headings 0 / 30 / 210 / 240 / 330 in different runs, at 64 elsewhere).
 * CHI_C725=1 (runtime, default OFF): the frame's packets are parsed FORWARD from the buffer start to the pointer (every
 * packet = tag word with its length; nothing is skipped by type) and every reflection quad of the sky page (FT4, panorama
 * rows v <= 126, texture running upward on screen; the rest of page 8 holds other textures) is halved, as C380 / C601 do
 * for the dome run they find. Whatever the dome shares the buffer with (peds, sea / shore quads, world) no longer matters.
 * CHI_C725_DEBUG=1: one log line per 120 frames. Host-only like C380 (M8: a colour byte per dome polygon in the C76D branch). */
static int c725_on(void) { static int v = -1; if (v < 0) v = c364_sw("CHI_C725"); return v; }
static uint32_t c725_skypage(void) {                    /* the sky's texture page (LoadSky: tpage word 0x800974F8, VRAM 512,0) */
    uint32_t t = psx_mod_read_half(0x800974F8u) & 0x1Fu;
    return t ? t : 8u;
}
static int c725_refl(uint32_t q, uint32_t page) {        /* a sky-row FT4 of the sky page whose texture runs upward = reflection */
    if ((psx_mod_read_half(q + 22u) & 0x1Fu) != page) return 0;
    int32_t v0 = psx_mod_read_byte(q + 13u), v2 = psx_mod_read_byte(q + 29u);
    int32_t y0 = (int16_t)psx_mod_read_half(q + 10u), y2 = (int16_t)psx_mod_read_half(q + 26u);
    return (v2 - v0) * (y2 - y0) < 0 && v0 <= 126 && v2 <= 126;
}
static void c725_sky_halve(uint32_t start, uint32_t end) {
    /* one forward pass over the frame's packets so far: every reflection quad of the sky page (rows v <= 126 = the dome's
     * panorama; the rest of page 8 holds other textures) is halved, wherever it sits in the buffer */
    uint32_t page = c725_skypage();
    int packets = 0, halved = 0;
    for (uint32_t a = start; a + 4u <= end && packets < 40000; packets++) {
        uint32_t n = psx_mod_read_word(a) >> 24;
        if (n == 9u && (psx_mod_read_byte(a + 7u) & 0xFCu) == 0x2Cu && a + 40u <= end && c725_refl(a, page)) {
            uint32_t c = psx_mod_read_word(a + 4u);
            psx_mod_write_word(a + 4u, (c & 0xFF000000u) | ((c >> 1) & 0x007F7F7Fu));
            halved++;
        }
        a += 4u * (n + 1u);
    }
    static int dbg = -1; if (dbg < 0) dbg = c364_sw("CHI_C725_DEBUG");
    static uint32_t k;
    if (dbg && (k++ % 120u) == 0u) {
        fprintf(stdout, "driver.chicago: C725 sky: %d packets parsed, %d reflection quads halved (sky page %u), ped flag %u\n",
                packets, halved, (unsigned)page, (unsigned)psx_mod_read_word(0x800970D0u));
        fflush(stdout);
    }
}
static void c380_sky_halve(void) {
    if (!c380_on() || !s_c380_skyb_live || d2_city() < 0 || c380_t("nohalve")) return;
    static uint32_t lastfc = 0xFFFFFFFFu;
    uint32_t fc = psx_mod_read_word(0x80097534u);
    if (fc == lastfc) return;
    lastfc = fc;
    uint32_t db = psx_mod_read_word(0x80097530u), p = psx_mod_read_word(db), start = psx_mod_read_word(db + 8u);
    if (p < start + 16u) return;
    if (c725_on()) { c725_sky_halve(start, p); return; }   /* C725 (#270): forward parse, independent of what follows */
    if ((psx_mod_read_word(p - 16u) >> 24) == 3u && (psx_mod_read_byte(p - 9u) & 0xFCu) == 0x60u) p -= 16u;   /* the fill TILE */
    if (c601_on()) { c601_sky_halve(p, start); return; }   /* C601 (#200) */
    uint32_t tp = 0xFFFFFFFFu; int n = 0, halved = 0;
    while (n < 160 && p >= start + 40u) {
        uint32_t q = p - 40u;
        if ((psx_mod_read_word(q) >> 24) != 9u || (psx_mod_read_byte(q + 7u) & 0xFCu) != 0x2Cu) break;
        uint32_t t = psx_mod_read_half(q + 22u) & 0x1FFu;
        if (tp == 0xFFFFFFFFu) tp = t; else if (t != tp) break;
        int32_t v0 = psx_mod_read_byte(q + 13u), v2 = psx_mod_read_byte(q + 29u);
        int32_t y0 = (int16_t)psx_mod_read_half(q + 10u), y2 = (int16_t)psx_mod_read_half(q + 26u);
        if ((v2 - v0) * (y2 - y0) < 0) {
            uint32_t c = psx_mod_read_word(q + 4u);
            psx_mod_write_word(q + 4u, (c & 0xFF000000u) | ((c >> 1) & 0x007F7F7Fu));
            halved++;
        }
        n++; p = q;
    }
    static int d601 = -1; if (d601 < 0) d601 = c364_sw("CHI_C601_DEBUG");   /* C601 (#200): the old walk every 120 frames too */
    if (c366_dbg() || d601) { static uint32_t nl; if (nl++ < 6u || (d601 && nl % 120u == 0u)) { fprintf(stdout, "driver.chicago: C380 sky: %d dome quads walked, %d reflection quads halved (tpage %u)\n", n, halved, (unsigned)tp); fflush(stdout); } }
}

/* ================================================= hooks ================================================= */
/* DrawCar entry (from_vblank 0: the frame's fixed point for PreLampStreak) and the model-table vblank (1: fallbacks) */
static void c364_tick_impl(int from_vblank) {
    if (from_vblank) c364_ab_poll();
    c364_frame();
    c365_frame();
    c366_frame();
    c366_frame_point(from_vblank);
    if (c380_on()) c380_sky_guard();             /* C380 (#123): level / package sky layout guard */
    if (c364_in_level()) c365_tint_flush();   /* the previous car's pool is complete when the next car starts */
}

/* ---- host cost (CHI_C364_PROF=1: every 600 game frames the host time spent in this file per frame, us) ---- */
#include <time.h>
static int c364_prof_on(void) { static int v = -1; if (v < 0) v = c364_sw("CHI_C364_PROF"); return v; }
static double s_c364_prof_ns; static uint32_t s_c364_prof_fc, s_c364_prof_frames;
static double c364_now(void) { struct timespec t; timespec_get(&t, TIME_UTC); return (double)t.tv_sec * 1e9 + (double)t.tv_nsec; }
#define C364_PROF(call) do { if (!c364_prof_on()) { call; } else { double t0_ = c364_now(); call; s_c364_prof_ns += c364_now() - t0_; } } while (0)
static void c364_body(struct CPUState* cpu) { C364_PROF(c364_body_impl(cpu)); }
static void c366_lamp(struct CPUState* cpu) { C364_PROF(c366_lamp_impl(cpu)); }
static int c365_point(struct CPUState* cpu, uint32_t ra) { int r = 0; C364_PROF(r = c365_point_impl(cpu, ra)); return r; }
static void c365_mapheight(struct CPUState* cpu) { C364_PROF(c365_mapheight_impl(cpu)); }
static void c365_begin(struct CPUState* cpu) { C364_PROF(c365_begin_impl(cpu)); }
static void c364_tick(int from_vblank) {
    C364_PROF(c364_tick_impl(from_vblank));
    if (!c364_prof_on() || from_vblank) return;
    uint32_t fc = psx_mod_read_word(0x80097534u);
    if (fc != s_c364_prof_fc) { s_c364_prof_fc = fc; s_c364_prof_frames++; }
    if (s_c364_prof_frames >= 600u) {
        fprintf(stdout, "driver.chicago: C364PROF %.1f us per game frame (C364 %d C365 %d C366 %d, city %d, night %d)\n",
                s_c364_prof_ns / 1000.0 / s_c364_prof_frames, s_c364_mode, s_c365_mode, s_c366_mode, d2_city(), s_chi_night);
        fflush(stdout);
        s_c364_prof_ns = 0; s_c364_prof_frames = 0;
    }
}
