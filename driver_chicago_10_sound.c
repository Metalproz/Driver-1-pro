/* driver_chicago_10_sound.c: part 10 of 15 of driver_chicago.c (C897).
 * #included by driver_chicago.c in this order, not compiled alone; it uses the statics of the parts before it.
 * Holds:
 *   - engine and horn banks in SPU memory (C42, C121, C137, C177, C583), thunder (C175), horns (C143, C191, C440)
 *   - gears / burnout / revs (C664, C688, C692, C718, C787), crash samples (C581, C669, C731)
 ==== C897 end of the part header ==== */
/* C42 r3 (e) (Infrastructure 18.10., user R32 option A3): Driver 2's car engine sounds. Driver 1 plays every car with
 * bank 0's samples 1 (engine loop, 57.7 KB @ 22 kHz) and 2 (15.4 KB loop): the player on channels 0 / 1, the two nearest
 * AI cars on channels 7 / 8 (FUN_0004C438 starts them, FUN_0004CA5C moves them to cars each frame). In Chicago (car set 4)
 * after the level's bank 0 is in SPU RAM, the plugin writes Driver 2's car banks 12 / 4 / 13 (engine + idle loops,
 * assets/car_sfx.bin, 66.3 KB) into the 71.5 KB of samples 1-2 and points bank 0's table at them: samples 1 / 2 = bank 12
 * (the player and civilian model 2 = D2 1), 16 / 17 = bank 4 (D2 2 and the cop, as Driver 2's mapping), 18 / 19 = bank 13
 * (D2 3); the table's rate field makes FUN_0004D968 / 0x4DACC pitch them for 16 kHz. An AI engine channel that moves to a
 * car of another model is restarted on that model's sample (voice start address + key-on). Driver 1's horn / siren /
 * other samples stay. Host-only (M8: a Chicago SFX lump on the disc + the same table / restart in guest code). */
extern uint8_t* spu_get_ram_ptr(void);
extern void spu_write(uint32_t addr, uint32_t value);
extern uint32_t spu_read(uint32_t addr);
static uint32_t s_sfx_done_addr;                        /* bank 0 sample-1 address the replacement was done for */
#define SFX_TAB 0x800BCA74u                             /* bank 0 table: {addr, size, loop, rate} x 32 (bank b at + b * 0x200) */

static uint32_t sfx_sample_for_model(uint32_t model) {
    switch (model) {
        case 1: case 3: return 16u;                    /* cop (D2 0) and civilian D2 2: bank 4 */
        case 4: return 18u;                            /* D2 3: bank 13 */
        default: return 1u;                            /* civilian D2 1, the special, the player: bank 12 */
    }
}


/* R36 (user: Driver 2's exact model -> bank mapping + horns): assets/car_sfx.bin "CSX2" (build_package car_sfx_v2): every
 * sample of the civilian banks (Driver 2's MapCarIndexToBank: cop + D2 2 -> 4, D2 1 -> 12, D2 3 -> 13), of the player
 * choices' banks and of the specials' banks (engine / idle resampled to 11 kHz, horn 8 kHz) + a map (bank by Driver 1
 * model / player choice / special). SPU RAM (Driver 1's InitSound blocks, nothing of Driver 1's lost):
 *   - bank 0 samples 1-2 (73184 B, Driver 1's engine loops, unused in Chicago): the civilian engines / idles, their
 *     horns, the player's horn and the special's horn;
 *   - the music block's tail (block 0x19000 minus the loaded song bank, >= 21 KB in Chicago): the player's engine / idle;
 *   - the mission block's tail (0x21800 minus Take a Ride's bank, ~20 KB): the special's engine / idle (reloaded when the
 *     special swaps; only while no car uses it).
 * Bank 0 table slots: 1 / 2 player engine / idle (channels 0 / 1 restarted on them), 16..23 civilian / special engines,
 * 24..28 horns. AI engine channels 7 / 8 follow their car's model. Horns (new: Driver 1 has none; sample 0 is the crash):
 * the player's on R3 (held = repeated), civilians honk at the player like Driver 2's civ_ai (a car closing on the player
 * ahead of it, max one at a time, cooldown), all on voice 4 (channel 4: two-player only). Host-only (M8: guest code). */
#define SFX_V2_MAGIC 0x32585343u
#define SFX_BANK_BASE 0x800BD484u
typedef struct { int32_t bank, kind, size, loop, rate; uint32_t off; } SfxSmp;
static SfxSmp s_sx[48]; static int s_sx_n; static const uint8_t* s_sx_map; static const uint8_t* s_sx_map_day;
static uint32_t s_sx_done, s_sx_player, s_sx_spc, s_sx_slot_ok;
static uint32_t s_sx_reg[2][2];                    /* [0] music tail, [1] mission tail: {start, end} */
static uint32_t s_sx_pmis;                         /* Q83: the player's engine / idle start in the mission block (0 = not there) */
static void sx_reset(void) { s_sx_n = 0; s_sx_map = s_sx_map_day = NULL; s_sx_done = 0; s_sx_player = 0xFFFFFFFFu; s_sx_spc = 0; s_sx_pmis = 0; }

static int sx_find(int bank, int kind) {
    for (int i = 0; i < s_sx_n; i++) if (s_sx[i].bank == bank && s_sx[i].kind == kind) return i;
    return -1;
}
static void sx_civ_banks(void);
static int sx_parse(void) {
    if (s_sx_n) return 1;
    uint32_t mg; memcpy(&mg, s_sfx, 4);
    if (mg != SFX_V2_MAGIC || s_sfx_n < 8u) return 0;
    int32_t n; memcpy(&n, s_sfx + 4, 4);
    if (n <= 0 || n > 48 || 8u + 20u * (uint32_t)n + 28u > s_sfx_n) return 0;
    uint32_t dp = 8u + 20u * (uint32_t)n + 28u;
    s_sx_map = s_sx_map_day = s_sfx + 8u + 20u * (uint32_t)n;
    if (s_civ_t == 1 && s_sx_map_night_ok) s_sx_map = s_sx_map_night;   /* C147 (3) */
    for (int i = 0; i < n; i++) {
        int32_t h[5]; memcpy(h, s_sfx + 8u + 20u * (uint32_t)i, 20);
        s_sx[i].bank = h[0]; s_sx[i].kind = h[1]; s_sx[i].size = h[2]; s_sx[i].loop = h[3]; s_sx[i].rate = h[4];
        s_sx[i].off = dp;
        dp += ((uint32_t)h[2] + 15u) & ~15u;
        if (dp > s_sfx_n) return 0;
    }
    s_sx_n = n;
    sx_civ_banks();
    return 1;
}
/* copy sample i to SPU address dst, table slot `slot` */
static void sx_put(uint8_t* spu, int i, uint32_t dst, uint32_t slot) {
    /* C820 (#338, always on): the destination comes from guest tables (SFX_TAB / bank bases); a corrupted table (C584's
     * 0x01010101 rows) must not become a host write past the 512 KB SPU RAM. Valid data: never taken. */
    if (!spu || i < 0 || i >= s_sx_n || s_sx[i].size < 0 || dst >= 0x80000u || (uint32_t)s_sx[i].size > 0x80000u - dst) {
        static int told; if (told++ < 4) fprintf(stdout, "driver.chicago: C820 sound sample %d not placed: SPU 0x%08X + %d outside SPU RAM\n",
                                                i, (unsigned)dst, (i >= 0 && i < s_sx_n) ? (int)s_sx[i].size : -1);
        return;
    }
    memcpy(spu + dst, s_sfx + s_sx[i].off, (size_t)s_sx[i].size);
    uint32_t e = SFX_TAB + 16u * slot;
    psx_mod_write_word(e, dst);
    psx_mod_write_word(e + 4u, (uint32_t)s_sx[i].size);
    psx_mod_write_word(e + 8u, (uint32_t)s_sx[i].loop);
    psx_mod_write_word(e + 12u, (uint32_t)s_sx[i].rate);
}
/* end of the samples of SPU bank b (table at SFX_TAB + b * 0x200), 0 when empty */
/* C155 (a): bytes the last LoadSoundBank (0x8004E214, entry hook) uploaded per bank: a bank with more than 32 samples (Havana
 * night's song: 35) has samples past its 32-entry table, so the table scan alone ends too early and the player's engine
 * landed on the song's last three instruments. Host-side (the car-sound placement is plugin logic, M8 list). */
static uint32_t s_bank_len[8];
static uint32_t s_bank_cnt[8];         /* C583: samples of the last load per bank (0 = unknown) */
/* C159 diagnostic (user 'd2 cities 9': the Havana mini stops with a gap before the car it rams): FUN_80067838(rec a, rec b,
 * out) = Driver 1's car-car SAT on two box records built by FUN_80067C9C (+0x30.. centre, +0x40 / +0x44 half x / z). With
 * CHI_BOXLOG=1 every pair that involves the player (a record centre within 1200 of car 0) is printed (half sizes, centre
 * distance), at most 4 per second. Off by default (no cost beyond the hook call). */
void chi_c669_sat(void);                                 /* C669 (#224): chicago/c669/c669_crash.c */
static void boxsat_entry(struct CPUState* cpu, uint32_t address) {
    (void)address;
    chi_c669_sat();                                      /* C669 (#224): the crash timer per car pair (inert without CHI_C669) */
    c640_sat(cpu);                                      /* #207 C640 GIANT mass (before GHOST moves the record) */
    c629_sat(cpu);                                       /* #204 C629 GHOST: the player's record out of this test */
    static int on = -1; static uint32_t last_vb, n_vb;
    if (on < 0) { const char* e = getenv("CHI_BOXLOG"); on = e && *e == '1'; }
    if (!on) return;
    uint32_t a = cpu->gpr[4], b = cpu->gpr[5];
    int32_t px = fr32(0x8009B0A4u + 0x18u), pz = fr32(0x8009B0A4u + 0x20u);
    int32_t ax = fr32(a + 0x30u), az = fr32(a + 0x38u), bx = fr32(b + 0x30u), bz = fr32(b + 0x38u);
    if (abs(ax - px) + abs(az - pz) > 1200 && abs(bx - px) + abs(bz - pz) > 1200) return;
    uint32_t vb = psx_mod_read_word(0x80095250u);
    if (vb / 15u != last_vb) { last_vb = vb / 15u; n_vb = 0; }
    if (n_vb++ >= 1u) return;
    fprintf(stdout, "driver.chicago: C159 box pair a(%d,%d half %d/%d) b(%d,%d half %d/%d) dist %.0f player (%d,%d)\n",
            ax, az, fr32(a + 0x40u), fr32(a + 0x44u), bx, bz, fr32(b + 0x40u), fr32(b + 0x44u),
            sqrt((double)(ax - bx) * (ax - bx) + (double)(az - bz) * (az - bz)), px, pz);
    fflush(stdout);
}
static void soundbank_entry(struct CPUState* cpu, uint32_t address) {
    (void)address;
    uint32_t bank = cpu->gpr[6], size = cpu->gpr[5], count = psx_mod_read_word(cpu->gpr[4] | 0x80000000u);
    if (bank >= 8u) return;
    s_bank_len[bank] = (count <= 256u && size >= count * 16u + 4u) ? size - (count * 16u + 4u) : 0u;
    s_bank_cnt[bank] = count <= 256u ? count : 0u;
    if (count > 32u)
        fprintf(stdout, "driver.chicago: C155 sound bank %u: %u samples, %u bytes (table holds 32)\n", (unsigned)bank,
                (unsigned)count, (unsigned)s_bank_len[bank]);
}
static int c583_on(void);
static uint32_t sx_bank_end(uint32_t b) {
    uint32_t end = 0;
    /* C583 (#193): Driver 1 writes only the loaded bank's own table rows; rows past its count keep the previous level's
     * bigger song (probe 55: Las Vegas' song end 0x3E500 stayed in Havana's / Chicago's / Rio's Survival music table -> 'music
     * tail 16144 B' instead of 38176 -> no room for a Driver 1 car's engine). With CHI_C583 the scan stops at the count. */
    uint32_t kmax = (c583_on() && b != 0u && b < 8u && s_bank_cnt[b] && s_bank_cnt[b] < 32u) ? s_bank_cnt[b] : 32u;
    for (uint32_t k = 0; k < kmax; k++) {
        uint32_t a = psx_mod_read_word(SFX_TAB + 0x200u * b + 16u * k), z = psx_mod_read_word(SFX_TAB + 0x200u * b + 16u * k + 4u);
        if (a && z && a < 0x80000u && a + z > end) end = a + z;
    }
    uint32_t base = psx_mod_read_word(SFX_BANK_BASE + 4u * b);  /* C155 (a): the bank's real byte size */
    if (b < 8u && s_bank_len[b] && end && base && base < 0x80000u && base + s_bank_len[b] > end) end = base + s_bank_len[b];
    return end;
}
/* C175 thunder (exe c175 THCV, words THPLAY 0x800937F0 / THRA): Driver 2's thunder (assets/thunder.bin: u32 rate, u32
 * size, VAG = VOICES2 lump 1 sample 8) at the top of the mission sound block (C175_RES bytes kept free there: in Driver 2
 * cities above the special / Q83 player engines, in Driver 1 cities above Take a Ride's bank), bank 0 table entry 31; the timer runs
 * only while a Take a Ride level runs that the player started with Rain (C174) and the sample is in place (classic Driver 1
 * missions: THPLAY stays 0, THCV only passes on to the lightning). Host-only: the upload (M8: a CD read into SPU RAM at level load). */
#define C175_THPLAY 0x800937F0u                          /* exe c175: the pitch of a thunder to play (0 = none) */
#define C175_RES  0x2000u
static uint8_t* s_thd; static uint32_t s_thd_n, s_thd_rate; static int s_thd_state;
static int thunder_loaded(void) {
    if (!s_thd_state) {
        s_thd_state = -1;
        FILE* f = fopen(ASSET_ROOT "thunder.bin", "rb");
        uint32_t h[2];
        if (f && fread(h, 4, 2, f) == 2u && h[1] > 0u && h[1] < C175_RES - 16u && (s_thd = (uint8_t*)malloc(h[1])) != NULL
            && fread(s_thd, 1, h[1], f) == h[1]) { s_thd_n = h[1]; s_thd_rate = h[0]; s_thd_state = 1; }
        if (f) fclose(f);
    }
    return s_thd_state == 1;
}
static void thunder_vblank(int raining) {
    /* never before the game's exe + our mod plan are in RAM (PCAVE's first word): during the BIOS boot this RAM is the
     * BIOS's (a THON = 0 write there crashed the boot: FAIL-FAST dispatch 0x30303030 at vblank 976) */
    if (psx_mod_read_word(0x800932C8u) != 0x8F87CC30u) return;
    uint32_t on = 0;
    uint8_t* spu = spu_get_ram_ptr();
    uint32_t b4 = psx_mod_read_word(SFX_BANK_BASE + 16u);
    if (raining && spu && thunder_loaded() && b4 && b4 + 0x21800u <= 0x80000u
        && s_lvl_seen && s_vbl_n - s_lvl_beat <= LVL_BEAT_MAX) {
        uint32_t at = (b4 + 0x21800u - s_thd_n) & ~15u;
        uint32_t q_end = sx_bank_end(4u);
        if (!q_end || q_end <= at) {                            /* Take a Ride's bank 4 (Driver 1 cities) ends below it */
            uint32_t e = SFX_TAB + 16u * 31u;
            if (psx_mod_read_word(e) != at || memcmp(spu + at, s_thd, 16) != 0) {
                memcpy(spu + at, s_thd, s_thd_n);
                psx_mod_write_word(e, at); psx_mod_write_word(e + 4u, s_thd_n);
                psx_mod_write_word(e + 8u, 0u); psx_mod_write_word(e + 12u, s_thd_rate);
                fprintf(stdout, "driver.chicago: C175 thunder sample at SPU 0x%05X (%u B)\n", (unsigned)at, (unsigned)s_thd_n);
            }
            on = 1;
        }
    }
    /* the timer (REDRIVER2 RequestThunder / DoThunder): every game frame of a lightning burst (counter 0x80096AAC < 0) arms
     * it to the thunder's distance (1..19 frames); after the burst it counts down; at 0 THPLAY = the pitch (3072..5119):
     * the exe cave THCV plays bank 0 sample 31 in the next rain frame and clears it */
    static int32_t timer = -1; static uint32_t last_fc;
    uint32_t fc = psx_mod_read_word(0x800970D8u);
    if (!on) { timer = -1; if (psx_mod_read_word(C175_THPLAY)) psx_mod_write_word(C175_THPLAY, 0u); }
    else if (fc != last_fc) {
        if ((int32_t)psx_mod_read_word(0x80096AACu) < 0) timer = 1 + rand() % 19;
        else if (timer > 0 && --timer == 0) { psx_mod_write_word(C175_THPLAY, 3072u + (uint32_t)(rand() & 2047)); timer = -1; }
    }
    last_fc = fc;
}
/* C127 (user R65: a sound at the start of loading a D2 map after any map was played): while no game frame runs (menu /
 * loading screen) the previous level's car channels still own their voices; restarting them keyed the engine on over the
 * music block that the load is refilling (spu_voices: voice 0 vol 0x3F90 at 0x3CB30, ~1 s loud noise). s_sx_live = the
 * game's frame counter moved in the last 8 vblanks; outside of it a restart only retargets the channel (attr address /
 * rate) and keys the voice OFF; the game keys its car channels on itself when the level starts. */
static int s_sx_live;
static int c191_on(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C191"); on = !(e && e[0] == '0'); }
    return on;
}
/* restart a logical channel's voice on table slot `slot` (attr addr + rate, voice start address, key on) */
static void sx_restart(uint32_t ch, uint32_t slot) {
    uint32_t base = 0x800BD498u + 0x84u * ch, e = SFX_TAB + 16u * slot;
    uint32_t want = psx_mod_read_word(e);
    if (!want || want == psx_mod_read_word(base + 0x1Cu)) return;
    uint32_t vmask = psx_mod_read_word(base) & 0xFFFFFFu, v = 0;
    while (v < 24u && !(vmask & (1u << v))) v++;
    if (v >= 24u) return;
    psx_mod_write_word(base + 0x1Cu, want);
    psx_mod_write_word(base + 0x44u, psx_mod_read_word(e + 12u));
    if (!s_sx_live) {                                        /* C127: no key-on outside of a running game */
        if (v < 16u) spu_write(0x1F801D8Cu, 1u << v); else spu_write(0x1F801D8Eu, 1u << (v - 16u));
        return;
    }
    spu_write(0x1F801C06u + 16u * v, (want >> 3) & 0xFFFFu);
    if (ch == 4u && c191_on()) {                             /* C191: the horn's own pitch + length before the key-on */
        uint32_t rate = psx_mod_read_word(base + 0x44u);
        int32_t arg = (int16_t)psx_mod_read_half(base + 0x50u);
        uint32_t pm = arg > 0x80 ? ((uint32_t)psx_mod_read_half(base + 0x52u) * (uint32_t)arg) >> 12 : 0u;
        if (rate && pm) {
            uint32_t pitch = (uint32_t)((uint64_t)rate * pm / 44100u);
            if (pitch > 0x3FFFu) pitch = 0x3FFFu;
            spu_write(0x1F801C04u + 16u * v, pitch);
            psx_mod_write_half(base + 0x14u, (uint16_t)pitch);
            uint32_t per = (uint32_t)(((uint64_t)rate * pm >> 12) / 60u), size = psx_mod_read_word(e + 4u);
            if (per && size) { uint32_t len = size * 2u / per; psx_mod_write_half(base + 0x42u, (uint16_t)(len > 0xFFFFu ? 0xFFFFu : len)); }
        }
    }
    if (v < 16u) spu_write(0x1F801D88u, 1u << v); else spu_write(0x1F801D8Au, 1u << (v - 16u));
}
/* C191 (Polish audit 02.11.: Driver 2 horns chopped / too fast at each restart): Driver 1 re-keys its R1 horn every 11 game
 * frames (counter 0x80096FE4); Driver 2 (DealWithHorn) restarts it only after the whole sample. While R1 is held
 * (0x80097080) and channel 4's voice plays the pack horn `ha`: counter >= 2 until the voice's ENDX bit, then 1 (Driver 1
 * re-keys in the next frame); on release the voice is keyed off. Pitch + length at the restart: sx_restart. CHI_C191=0 off.
 * PS1 path (M8): exe words 0x800234D8 (slot 8 -> the pack horn's slot) / 0x800234DC (11 -> its length in frames). */
#define C247_DEF 1                       /* tested 08.11. (runner c247_horn) */
/* C247 (Infrastructure #63 08.11., user probe 44 Rio: 'held the horn, it played once, spamming it afterwards it doesn't
 * play'): a NEW press found the previous press's horn voice keyed off but still running silently to its sample end (ENDX
 * clear; a Rio model 4 horn is 1.4 s), so the hold rule above set the counter to 2 before Driver 1's R1 code ran: no key-on
 * until that silent voice ended (runner c247_horn: 3 of 8 taps silent, a hold right after a tap silent up to 1.4 s). Driver
 * 2 (main.c: horn.on -> DealWithHorn starts the horn at the press, StopChannel at the release) starts every press. Fix: the
 * counter is held only after Driver 1 keyed the horn in THIS press (counter seen > 2 = its fresh 11). CHI_C247=0: off. */
static int c247_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C247"); v = e && *e ? *e != '0' : C247_DEF; }
    return v;
}
static void horn_hold_vblank(uint32_t ha) {
    if (!c191_on() || !ha) return;
    static uint32_t held, keyed;
    uint32_t base = 0x800BD498u + 0x84u * 4u;
    uint32_t vmask = psx_mod_read_word(base) & 0xFFFFFFu, v = 0;
    while (v < 24u && !(vmask & (1u << v))) v++;
    if (v >= 24u) { held = 0; keyed = 0; return; }
    int ours = psx_mod_read_word(base + 0x1Cu) == ha;
    if (psx_mod_read_word(0x80097080u)) {
        if (!held) keyed = 0;                                /* C247: a new press */
        held = 1;
        if (psx_mod_read_word(0x80096FE4u) > 2u) keyed = 1; /* Driver 1 keyed the horn in this press */
        if (c247_on() && !keyed) return;
        if (!ours) return;
        uint32_t endx = v < 16u ? (spu_read(0x1F801D9Cu) >> v) & 1u : (spu_read(0x1F801D9Eu) >> (v - 16u)) & 1u;
        uint32_t c = psx_mod_read_word(0x80096FE4u);
        if (!endx) { if (c < 2u) psx_mod_write_word(0x80096FE4u, 2u); }
        else if (c > 1u) psx_mod_write_word(0x80096FE4u, 1u);
    } else if (held) {
        held = 0; keyed = 0;
        if (ours) { if (v < 16u) spu_write(0x1F801D8Cu, 1u << v); else spu_write(0x1F801D8Eu, 1u << (v - 16u)); }
    }
}
/* C177: a Driver 2 pack driving in a Driver 1 city plays its own engine / idle (pack SNDB, 11 kHz): placed after the music
 * bank (block tail up to bank 3's base) or, when that is too small, after Take a Ride's mission bank (up to the block top,
 * minus the C175 thunder reserve in Rain); bank 0 table slots 1 / 2, channels 0 / 1 restarted. Driver 1 packs keep Driver 1's
 * shared engine (bank 0 samples 1 / 2, untouched; the AI cars use them too). The pair sits in table slots 29 / 30 and only the
 * player's channels 0 / 1 are restarted on them (again when the game re-keys them on its own slot). Host-only (M8: SPU upload).
 * C176 (Infrastructure #8): the Euro Demo 43 Buick (INFO flags 0x40) plays its own demo engine the same way. A Driver 2 pack's
 * own horn (SNDB kind 2, 8 kHz, 1.4-6.3 KB) goes behind the pair (else into the other region) as table slot 27; Driver 1's R1
 * horn (0x800234D4: FUN_8004D740(4, 0, 8, player pos 0x8009B16C, ..), not in player cop mode 0x80096840) = channel 4 on
 * entry 8 with the player's position pointer at +0x5C -> restarted on slot 27 (AI horns start entry 6..8 on any free channel
 * with their own car's pointer: untouched). Driver 1 cars / the demo Buick: Driver 1's shared horn s8 (= their own). */
static int pack_own_sound_d1(void) {
    uint32_t n; const uint8_t* c = pack_chunk("INFO", &n);
    if (!c || n < 16u) return 0;
    return le32(c) == 2 || (le32(c) == 1 && (le32(c + 12) & 0x40));
}
static void c676_pack_siren(const uint8_t** smp, uint32_t* sz, uint32_t* rate, uint32_t* loop);   /* C676 (#239): chicago/c676 */
static int c676_active(uint32_t at);
static void c676_retarget(uint32_t at);
void d1pack_sound_vblank(void) {
    static uint32_t placed_at, horn_at;
    if (!d1pack_now() || !pack_own_sound_d1() || !(s_lvl_seen && s_vbl_n - s_lvl_beat <= LVL_BEAT_MAX)) { placed_at = horn_at = 0; return; }
    uint8_t* spu = spu_get_ram_ptr();
    uint32_t n; const uint8_t* c = pack_chunk("SNDB", &n);
    if (!spu || !c || n < 4u) return;
    const uint32_t eh = SFX_TAB + 16u * 27u;
    /* C226e (Infrastructure #57 07.11., user probe 43: 'when changing cars the original car's engine sound takes over'):
     * this vblank re-keyed the player channels 0 / 1 onto the pack's own engine (slots 29 / 30) whenever Driver 1 keyed
     * them on slots 1 / 2 - also while Tanner drives a taken Driver 1 traffic car (C204 1b), which then sounded like the own
     * car. Driver 2 StartPlayerCarSounds plays the car's own model bank; a Driver 1 traffic car's own sound is Driver 1's
     * shared engine / idle (bank 0 samples 1 / 2, what the AI cars play): channels 0 / 1 go back on slots 1 / 2 (once,
     * resident sample: no load) and the pack's sound comes back when he drives the own car again (the re-key below). The
     * pack horn retarget (R1) is skipped too: the taken car honks with Driver 1's horn. CHI_C226E=0: off. */
    {
        static int v = -1;
        if (v < 0) { const char* e2 = getenv("CHI_C226E"); v = !(e2 && *e2 == '0'); }
        if (v && chi_c204_player_model() != 0) {
            if (placed_at > 1u && psx_mod_read_word(0x800BD498u + 0x1Cu) == placed_at) {
                int live = s_sx_live; s_sx_live = 1;
                sx_restart(0u, 1u); sx_restart(1u, 2u);
                s_sx_live = live;
            }
            return;
        }
    }
    int hh = chi_c204_horn_hold();                           /* C292: getting out of a taken car: its (Driver 1) horn */
    c676_retarget(horn_at);                                  /* C676 (#239, CHI_C676): a D2 police pack's own siren (slot 27) */
    if (!hh && horn_at > 1u && psx_mod_read_word(eh) == horn_at && !c676_active(horn_at)) horn_hold_vblank(horn_at);   /* C191 */
    if (!hh && horn_at > 1u && psx_mod_read_word(eh) == horn_at) {    /* the player's R1 horn -> the pack's own */
        uint32_t c4 = 0x800BD498u + 0x84u * 4u, s8 = psx_mod_read_word(SFX_TAB + 16u * 8u);
        if (s8 && psx_mod_read_word(c4 + 0x1Cu) == s8 && (psx_mod_read_word(c4 + 0x5Cu) | 0x80000000u) == 0x8009B16Cu) {
            int live = s_sx_live; s_sx_live = 1;
            sx_restart(4u, 27u);
            s_sx_live = live;
        }
    }
    if (placed_at && psx_mod_read_word(SFX_TAB + 16u * 29u) == placed_at && psx_mod_read_word(0x800BD498u + 0x1Cu) == placed_at) return;
    const uint8_t* smp[3] = { NULL, NULL, NULL }; uint32_t sz[3] = { 0, 0, 0 }, rate[3] = { 0, 0, 0 }, loop[3] = { 0, 0, 0 };
    uint32_t k = (uint32_t)le32(c), q = 4u;
    for (uint32_t i = 0; i < k && q + 16u <= n; i++) {
        uint32_t kind = (uint32_t)le32(c + q), rt = (uint32_t)le32(c + q + 4), lp = (uint32_t)le32(c + q + 8), z = (uint32_t)le32(c + q + 12);
        if (q + 16u + z > n) break;
        if (kind < 3u) { smp[kind] = c + q + 16u; sz[kind] = z; rate[kind] = rt; loop[kind] = lp; }
        q += 16u + ((z + 3u) & ~3u);
    }
    if (!smp[0] || !smp[1]) return;
    if (pack_game() != 2 || pack_is_police() || pack_is_siren_special()) smp[2] = NULL;   /* C575 (#191): R1 = the siren */     /* Driver 1 horn = their own; cops: R1 = the siren */
    c676_pack_siren(&smp[2], &sz[2], &rate[2], &loop[2]);    /* C676 (#239, CHI_C676): a D2 police pack: its city's siren in slot 27 */
    uint32_t need = ((sz[0] + 15u) & ~15u) + sz[1];
    uint32_t hneed = smp[2] ? sz[2] : 0u;
    uint32_t b2 = psx_mod_read_word(SFX_BANK_BASE + 8u), b3 = psx_mod_read_word(SFX_BANK_BASE + 12u), b4 = psx_mod_read_word(SFX_BANK_BASE + 16u);
    {   /* C584 (Infrastructure #193 20.11., probe 55: 'C177 pack engine does not fit (music tail 16842737, mission 202481, ...)'
         * in New York with the Havana bus pack, one line before the 013950 hoststall): the dump's sound tables (bank bases 0x800BD484,
         * bank rows, slot 29) are all 0x01010101 = overwritten by the C544 PVS decoder runaway (#185); this vblank saw its placed
         * engine 'gone' and re-placed it from garbage. CHI_C584=1 (runtime getenv, default OFF): bank bases must be inside SPU RAM
         * and in Driver 1's InitSound order (bank 2 < bank 3 < bank 4), else no placement and a clear log line (3 times). */
        static int c584 = -1; static uint32_t c584_seen;
        if (c584 < 0) { const char* e = getenv("CHI_C584"); c584 = e && *e == '1'; }
        if (c584 && !(b2 && b2 < b3 && b3 < b4 && b4 < 0x80000u)) {
            if (c584_seen < 3u) {                                    /* (the first 3 times) */
                c584_seen++;
                fprintf(stdout, "driver.chicago: C584 sound bank bases invalid (%08X %08X %08X): pack engine not placed (RAM overwritten?)\n",
                        (unsigned)b2, (unsigned)b3, (unsigned)b4);
            }
            return;
        }
    }
    uint32_t m_end = (sx_bank_end(2u) + 15u) & ~15u, q_end = (sx_bank_end(4u) + 15u) & ~15u, at = 0;
    uint32_t q_top = b4 + 0x21800u - (s_wx_run == WX_RAIN && thunder_loaded() ? C175_RES : 0u);
    int m_ok = m_end > b2 && b3 <= 0x80000u, q_ok = b4 && q_end > b4 && q_top <= 0x80000u;
    uint32_t m_lim = m_ok ? b3 : 0u, q_lim = q_ok ? q_top : 0u;
    if (m_ok && m_end + need <= b3) at = m_end;
    else if (q_ok && q_end + need <= q_top) at = q_end;
    if (!at) {
        if (placed_at != 1u) fprintf(stdout, "driver.chicago: C177 pack engine does not fit (music tail %d, mission %d, need %u)\n",
                                      (int)b3 - (int)m_end, (int)q_top - (int)q_end, (unsigned)need);
        placed_at = 1u; return;
    }
    uint32_t at2 = (at + sz[0] + 15u) & ~15u;
    memcpy(spu + at, smp[0], sz[0]); memcpy(spu + at2, smp[1], sz[1]);
    const uint32_t e1 = SFX_TAB + 16u * 29u, e2 = SFX_TAB + 16u * 30u;   /* not 1 / 2: Driver 1's AI cars share those */
    psx_mod_write_word(e1, at); psx_mod_write_word(e1 + 4u, sz[0]); psx_mod_write_word(e1 + 8u, loop[0]); psx_mod_write_word(e1 + 12u, rate[0]);
    psx_mod_write_word(e2, at2); psx_mod_write_word(e2 + 4u, sz[1]); psx_mod_write_word(e2 + 8u, loop[1]); psx_mod_write_word(e2 + 12u, rate[1]);
    int live = s_sx_live; s_sx_live = 1;
    sx_restart(0u, 29u); sx_restart(1u, 30u);
    s_sx_live = live;
    placed_at = at;
    horn_at = 1u;
    if (hneed) {                                             /* C176: the pack's horn behind the pair, else in the other region */
        uint32_t ha = (at2 + sz[1] + 15u) & ~15u, lim = at == m_end ? m_lim : q_lim;
        if (ha + hneed > lim) {
            ha = 0u;
            if (at == m_end && q_ok && q_end + hneed <= q_top) ha = q_end;
            else if (at != m_end && m_ok && m_end + hneed <= b3) ha = m_end;
        }
        if (ha) {
            memcpy(spu + ha, smp[2], sz[2]);
            psx_mod_write_word(eh, ha); psx_mod_write_word(eh + 4u, sz[2]); psx_mod_write_word(eh + 8u, loop[2]); psx_mod_write_word(eh + 12u, rate[2]);
            horn_at = ha;
        }
        fprintf(stdout, "driver.chicago: C176 pack horn %s SPU 0x%05X (%u B @%u Hz)\n", ha ? "at" : "does not fit, Driver 1's horn;",
                (unsigned)ha, (unsigned)sz[2], (unsigned)rate[2]);
    }
    fprintf(stdout, "driver.chicago: C177 pack engine / idle at SPU 0x%05X (%u B, %s)\n", (unsigned)at, (unsigned)need,
            at == m_end ? "music tail" : "mission block");
}
/* C121 (probe havana 1: Havana played Driver 1 / wrong car sounds): the civilian banks come from the loaded set's map
 * (Driver 2's car_banks[city] via build_package), not Chicago's fixed 12 / 4 / 13: the bank of D1 model 2 (civilian D2 1,
 * also the player's default) -> engine slots 20 / 21, horn 25; the cop's (model 1) -> 16 / 17, horn 24; the next other
 * bank of models 3 / 4 -> 18 / 19, horn 26. Chicago's map gives exactly the old 12 / 4 / 13 layout. */
static int s_civ_bank[3];                              /* [0] slots 20/21 + 25, [1] 16/17 + 24, [2] 18/19 + 26 */
static void sx_civ_banks(void) {
    s_civ_bank[0] = s_civ_bank[1] = s_civ_bank[2] = 0;
    if (!s_sx_map) return;
    s_civ_bank[0] = s_sx_map[2];
    s_civ_bank[1] = s_sx_map[1] != s_civ_bank[0] ? s_sx_map[1] : 0;
    for (int m = 3; m <= 4 && !s_civ_bank[2]; m++)
        if (s_sx_map[m] && s_sx_map[m] != s_civ_bank[0] && s_sx_map[m] != s_civ_bank[1]) s_civ_bank[2] = s_sx_map[m];
}
static uint32_t sx_engine_slot_of_bank(int bank) {
    if (!bank) return 0u;
    if (bank == s_civ_bank[0]) return 20u;
    if (bank == s_civ_bank[1]) return 16u;
    if (bank == s_civ_bank[2]) return 18u;
    return 0u;
}
static uint32_t sx_horn_slot_of_bank(int bank) {
    if (!bank) return 0u;
    if (bank == s_civ_bank[0]) return 25u;
    if (bank == s_civ_bank[1]) return 24u;
    if (bank == s_civ_bank[2]) return 26u;
    return 0u;
}
/* C204 1b (Infrastructure #32): the resident engine (+1 idle) / horn table slots of model m (as the AI voices 7 / 8 use
 * them); 0 = none (Driver 1 cities: one engine for every car) */
static void sx_restart(uint32_t ch, uint32_t slot);
/* C216 (Infrastructure #44 07.11., user probe 42: 'engine sounds gone after swapping maps, e.g. Chicago then Miami'): a car
 * taken in a Driver 2 city and still driven when the level was quit left its own car's bank 0 entries 1 / 2 (Chicago's
 * player engine in the music tail, SPU 0x3CD60 / 0x3F020) in C204's block; c204_mission_start put them back at the NEXT
 * map's mission parse, so Miami's player engine played whatever that map holds at Chicago's addresses (runner: Miami ch0
 * 0x3CD60 instead of 0x04720). Fix: the taken car's resident model sounds exist only in a Driver 2 city (s_sx_* is the last
 * D2 city's state, kept across Driver 1 levels), and c204_mission_start restores the own car's entries only while the
 * table still holds the taken car's (a restart / replay of the same level). CHI_C216=0: off. */
int chi_c216_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C216"); v = !(e && *e == '0'); }   /* default on (tested 07.11.) */
    return v;
}
int chi_c204_model_sfx(int m, uint32_t* eng, uint32_t* horn) {
    if (!s_sx_n || !s_sx_map || m < 1 || m > 5) return 0;
    if (chi_c216_on() && !chicago_active()) return 0;     /* C216: Driver 1 maps: one engine for every car */
    uint32_t e = m == 5 ? (s_sx_spc && psx_mod_read_word(SFX_TAB + 16u * 22u) ? 22u : 20u) : sx_engine_slot_of_bank((int)s_sx_map[m]);
    uint32_t h = m == 5 ? 28u : sx_horn_slot_of_bank((int)s_sx_map[m]);
    if (!e || !psx_mod_read_word(SFX_TAB + 16u * e) || !psx_mod_read_word(SFX_TAB + 16u * (e + 1u))) return 0;
    *eng = e;
    *horn = h && psx_mod_read_word(SFX_TAB + 16u * h) ? h : 0u;
    return 1;
}
void chi_c204_sx_restart(uint32_t ch, uint32_t slot) { sx_restart(ch, slot); }
#include "chicago/c664/c664_snd.c"   /* C664 (#224): ALL BUSES = one shared bus sound bank + Driver 2's AI engine pitch range (CHI_C664, default off) */
#include "chicago/c688/c688_snd.c"   /* C688 (#241): HELL chasers' engine pitch from their revs / HELL's drive factor (CHI_C688, default off) */
#include "chicago/c718/c718_gear.c"  /* C718 (#266): Driver 2 cars shift (thrust cut = the visible jolt) on Driver 2's gear table (CHI_C718, default off) */
#include "chicago/c787/c787_burn.c"  /* C787 (#305): Driver 2 cars burn out with Driver 2's spin thrust / release (CHI_C787, default off) */
#include "chicago/c692/c692_snd.c"   /* C692 / C693 (#243): Driver 2 cars rev / shift like Driver 2 (sound only); the demo Buick's idle pitch (default off) */

/* the horn voice (voice 4 = channel 4, used by Driver 1 only with two players) */
static int c129_horn_state(uint32_t c);           /* C129: -1 not a Driver 2-driven car, 0 / 1 = Driver 2 wants its horn */
int chi_c204_horn_state(int c);                    /* C204 (i): c204_plugin.c, 1 = blocked by Tanner (Driver 2 horn to Tanner) */
static uint32_t s_c129_honks;                     /* C129: horns played for Driver 2-driven cars (log) */
static void sx_horn_play(uint32_t slot, int32_t vol) {
    uint32_t e = SFX_TAB + 16u * slot, a = psx_mod_read_word(e), rate = psx_mod_read_word(e + 12u);
    if (!a || !rate) return;
    uint32_t v = 4u;
    if (vol < 0) vol = 0; if (vol > 0x3FFF) vol = 0x3FFF;
    spu_write(0x1F801C00u + 16u * v, (uint32_t)vol);
    spu_write(0x1F801C02u + 16u * v, (uint32_t)vol);
    uint32_t pitch = rate * 4096u / 44100u;
    spu_write(0x1F801C04u + 16u * v, pitch > 0x3FFFu ? 0x3FFFu : pitch);
    spu_write(0x1F801C06u + 16u * v, (a >> 3) & 0xFFFFu);
    spu_write(0x1F801C08u + 16u * v, 0x00FFu);      /* ADSR: fast attack, sustain level max */
    spu_write(0x1F801C0Au + 16u * v, 0x0000u);      /* sustain hold, release fast */
    spu_write(0x1F801D88u, 1u << v);
}

/* C312 (Infrastructure #102 10.11., user probe 46: 'on driver 2 maps the honks from the traffic cars sound monotone and don't
 * give directional sound from the area of the traffic car'): sx_horn_play above keyed every traffic horn on voice 4 with
 * one fixed pitch, left = right and a volume set once from the camera distance at the key-on. Driver 2 (civ_ai.c
 * SetUpCivCollFlags 'do horns'): at most two horns at once (hornchanflag[2] / horncarflag[2]), each on GetFreeChannel with
 * SpuSetVoiceAR 27, Start3DTrackingSound(chan, SOUND_BANK_CARS, bank * 3 + 2, car where, car linearVelocity) +
 * SetChannelVolume(-2000), channel time += Random2 % 30 (the car honks again only after that); gamesnd.c DoSounds then
 * re-applies every frame SetChannelPosition3 = sound.c UpdateVolumeAttributesS (CalculateVolume: 0xBD0000 / (dist + 2000),
 * fade 16000..20096, x 8000 / 4096; stereo: the side away from the car loses vol x 9/10 x |ang| / 1024, ang = the car's
 * angle from the camera's view direction folded into +-1024) + ComputeDoppler (dopplerScale = 4096 - 3 x (separation
 * rate - distance), FIXEDH(car velocity - camera velocity), camera velocity = the player car's in a car view) +
 * SetChannelPitch (rate x dopplerScale / 4096 / 44100). Here the same on Driver 1's one-shot channels 10..15 (Driver 1's
 * allocator rule as C204 (q): +0x41 / +0x42 free, else the non-looping one with the least time left; +0x5C = 0 so Driver
 * 1's tracking loop leaves the voice alone, +0x42 = the horn's vblanks + Random2 % 30: Driver 1's vblank handler keys it off
 * and frees it), position / velocity = the car's +0x18 / +0x40 (D2 hd.where / st.n.linearVelocity), listener = Driver 1's
 * sound camera 0x800BDCD8 (y stored negated, as Driver 2's cameraPos), view direction = the GTE camera matrix 0x800BBE84 rows
 * 0 / 2 (x row scaled 1.6: only the direction is used), distances in Driver 2 units (/ 1.32). Updated once per game frame
 * (paused game = untouched, Driver 1's PauseSFX keeps its volumes). Driver 1 itself is mono (FUN_8004E5E4: left = right);
 * only these horns pan. CHI_C312 (runtime getenv, default ON since the #102 window; =0 = sx_horn_play on voice 4). Host-only (M8:
 * the same ~80 words in a guest horn update; Driver 1's own FUN_8004D740 tracking path would give the distance / Doppler
 * part PS1-natively, mono). */
#define C312_N 2
int chi_c204_u2_foot(void);                        /* c204_plugin.c: Tanner on foot */
static int c312_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C312"); v = !(e && *e == '0'); } return v; }   /* default ON since the #102 window (=0 off) */
#define C312_LEAD C312_N                          /* C440 (#145): two more slots only for the chased car's LeadHorn (Driver 2 starts each on a free channel) */
static struct { uint32_t car, ch, voice, addr, rate, adsr; int on; int32_t srcvol; } s_c312[C312_N + 2];
static uint32_t s_c312_fc = 0xFFFFFFFFu, s_c312_n;
static uint32_t c312_rand(void) {                      /* Random2 stand-in (host; the horns are sound only, not game state) */
    static uint32_t r = 0x1234567u; r = r * 1103515245u + 12345u; return (r >> 16) & 0x7FFFu;
}
static int32_t c312_isqrt(int64_t v) { return v > 0 ? (int32_t)sqrt((double)v) : 0; }
/* the car's volume (L, R) and pitch as UpdateVolumeAttributesS + ComputeDoppler + SetChannelPitch */
static void c312_mix(uint32_t car, uint32_t rate, int32_t srcvol, uint32_t* vl, uint32_t* vr, uint32_t* pitch) {
    const uint32_t LIS = 0x800BDCD8u, MAT = 0x800BBE84u;
    int32_t sx = fr32(car + 0x18u), sy = fr32(car + 0x1Cu), sz = fr32(car + 0x20u);
    int64_t dx = (int64_t)sx - fr32(LIS), dy = (int64_t)sy + fr32(LIS + 4u), dz = (int64_t)sz - fr32(LIS + 8u);
    int32_t dist = c312_isqrt(dx * dx + dy * dy + dz * dz) * 100 / 132;          /* Driver 2 units */
    int32_t d = dist < 1024 ? 1024 : dist;
    int32_t fade = 0xBD0000 / (d + 2000), far = d - 16000;
    if (far > 4096) far = 4096;
    if (far > 0) fade = fade * (4096 - far) >> 12;    /* (the decomp's '* (4096 - d) / 4096' = Driver 1's >> 12 form) */
    int32_t vol = fade * (10000 + srcvol) / 4096;     /* srcvolume -2000 (SetChannelVolume; C440's LeadHorn: Start3DTrackingSound's 0) */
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
        int32_t ang = (int32_t)(atan2(side, fabs(fwd)) * 2048.0 / 3.14159265358979);   /* +-1024 = right / left, folded */
        int32_t damp = (v * 9 / 10) * (ang < 0 ? -ang : ang) / 1024;
        if (ang > 0) l = v - damp > 0 ? v - damp : 0;  /* the car on the right: the left side quieter */
        else if (ang < 0) r = v - damp > 0 ? v - damp : 0;
    }
    /* Doppler: the camera moves with the player's car in a car (Driver 2 camera_vel), else still */
    int onfoot = chi_c204_u2_foot();
    int64_t cvx = onfoot ? 0 : fr32(0x8009B0A4u + 0x40u), cvy = onfoot ? 0 : fr32(0x8009B0A4u + 0x44u), cvz = onfoot ? 0 : fr32(0x8009B0A4u + 0x48u);
    int64_t ex = dx * 100 / 132 + ((fr32(car + 0x40u) - cvx) >> 12) * 100 / 132;
    int64_t ey = dy * 100 / 132 + ((fr32(car + 0x44u) - cvy) >> 12) * 100 / 132;
    int64_t ez = dz * 100 / 132 + ((fr32(car + 0x48u) - cvz) >> 12) * 100 / 132;
    int32_t sep = c312_isqrt(ex * ex + ey * ey + ez * ez);
    int32_t ds = (sep - dist) * -3 + 4096;
    if (ds < 0) ds = 0;
    uint32_t p = (uint32_t)((uint64_t)rate * (uint32_t)ds / 44100u);
    *vl = (uint32_t)l; *vr = (uint32_t)r; *pitch = p > 0x3FFFu ? 0x3FFFu : p;
}
static int c312_busy(uint32_t car) {
    for (int k = 0; k < C312_N; k++) if (s_c312[k].on && s_c312[k].car == car) return 1;
    return 0;
}
static int c312_free_slot(void) {
    for (int k = 0; k < C312_N; k++) if (!s_c312[k].on) return k;
    return -1;
}
/* per game frame: DoSounds' SetChannelPosition3 for the live horns; a horn whose channel ran out (Driver 1 keyed it off)
 * or was taken by another sound frees its slot (civ_ai.c 'clear on timeout') */
static void c312_update(void) {
    uint32_t fc = psx_mod_read_word(0x800970D8u);
    int frame = fc != s_c312_fc;
    s_c312_fc = fc;
    for (int k = 0; k < C312_N + 2; k++) {               /* (+ C440's lead slots, never used while CHI_C440 is off) */
        if (!s_c312[k].on) continue;
        uint32_t ch = 0x800BD498u + 0x84u * s_c312[k].ch, v = s_c312[k].voice;
        if (psx_mod_read_half(ch + 0x42u) == 0u || psx_mod_read_word(ch + 0x1Cu) != s_c312[k].addr || psx_mod_read_word(ch + 0x5Cu)) {
            uint32_t a1 = spu_read(0x1F801C08u + 16u * v);   /* Driver 2 puts the voice's attack rate back */
            if (((a1 >> 8) & 0x7Fu) == 27u) spu_write(0x1F801C08u + 16u * v, s_c312[k].adsr);
            s_c312[k].on = 0;
            continue;
        }
        if (!frame || !s_sx_live) continue;
        uint32_t vl, vr, p;
        c312_mix(0x8009B0A4u + 0x18Cu * s_c312[k].car, s_c312[k].rate, s_c312[k].srcvol, &vl, &vr, &p);
        spu_write(0x1F801C00u + 16u * v, vl);
        spu_write(0x1F801C02u + 16u * v, vr);
        spu_write(0x1F801C04u + 16u * v, p);
    }
}
/* Start3DTrackingSound(GetFreeChannel(), ..) for car i's horn (table slot `slot`); 1 = keyed. c312_start_ex: horn slot k,
 * srcvolume, civ = civ_ai.c's extras (SpuSetVoiceAR 27, channel time + Random2 % 30); C440's LeadHorn = srcvolume 0, none */
static int c312_start_ex(int k, uint32_t i, uint32_t slot, int32_t srcvol, int civ);
static int c312_start(uint32_t i, uint32_t slot) { return c312_start_ex(c312_free_slot(), i, slot, -2000, 1); }
static int c312_start_ex(int k, uint32_t i, uint32_t slot, int32_t srcvol, int civ) {
    if (k < 0 || k > C312_N + 1 || s_c312[k].on || !s_sx_live) return 0;
    uint32_t e = SFX_TAB + 16u * slot, a = psx_mod_read_word(e), size = psx_mod_read_word(e + 4u), rate = psx_mod_read_word(e + 12u);
    if (!a || !rate || !size) return 0;
    int best = -1; uint32_t bt = 0;
    for (int c = 10; c < 16; c++) {                    /* Driver 1's allocator rule (FUN_8004E4B0) over the one-shot channels */
        uint32_t ch = 0x800BD498u + 0x84u * (uint32_t)c, tm = psx_mod_read_half(ch + 0x42u);
        if (psx_mod_read_byte(ch + 0x41u)) continue;
        if (!tm) { best = c; break; }
        if (!psx_mod_read_byte(ch + 0x40u) && (best < 0 || tm < bt)) { best = c; bt = tm; }
    }
    if (best < 0) return 0;
    uint32_t ch = 0x800BD498u + 0x84u * (uint32_t)best, mask = psx_mod_read_word(ch) & 0xFFFFFFu, v = 0;
    while (v < 24u && !(mask & (1u << v))) v++;
    if (v >= 16u) return 0;
    spu_write(0x1F801D8Cu, 1u << v);                   /* key off whatever it played (StopChannel) */
    uint32_t car = 0x8009B0A4u + 0x18Cu * i;
    uint32_t per = rate / 60u;                         /* bpf = samplerate x 4096 / 4096 / 60 */
    uint32_t len = per ? size / per * 2u + 2u : 60u;   /* CompleteSoundSetup: (length / bpf) x 2 + 2 (= FUN_8004D968's) */
    if (civ) len += c312_rand() % 30u;                 /* channels[].time += Random2 % 30 */
    psx_mod_write_word(ch + 0x5Cu, 0);                 /* no Driver 1 tracking: the update above owns the voice */
    psx_mod_write_byte(ch + 0x40u, 0);
    psx_mod_write_half(ch + 0x42u, (uint16_t)(len > 0xFFFFu ? 0xFFFFu : len));
    psx_mod_write_word(ch + 0x1Cu, a);
    psx_mod_write_word(ch + 0x44u, rate);
    uint32_t vl, vr, p;
    c312_mix(car, rate, srcvol, &vl, &vr, &p);
    s_c312[k].adsr = spu_read(0x1F801C08u + 16u * v);
    spu_write(0x1F801C00u + 16u * v, vl);
    spu_write(0x1F801C02u + 16u * v, vr);
    spu_write(0x1F801C04u + 16u * v, p);
    spu_write(0x1F801C06u + 16u * v, (a >> 3) & 0xFFFFu);
    if (civ) spu_write(0x1F801C08u + 16u * v, (s_c312[k].adsr & 0x80FFu) | (27u << 8));   /* SpuSetVoiceAR(chan, 27) */
    spu_write(0x1F801D88u, 1u << v);
    s_c312[k].on = 1; s_c312[k].car = i; s_c312[k].ch = (uint32_t)best; s_c312[k].voice = v; s_c312[k].addr = a; s_c312[k].rate = rate;
    s_c312[k].srcvol = srcvol;
    s_c312_n++;
    static int logged;
    if (logged < 40) {
        logged++;
        fprintf(stdout, "driver.chicago: C312 f%u horn car %u slot %u ch %d voice %u len %u vol %u/%u pitch 0x%04X\n",
                (unsigned)psx_mod_read_word(0x800970D8u), (unsigned)i, (unsigned)slot, best, (unsigned)v, (unsigned)len,
                (unsigned)vl, (unsigned)vr, (unsigned)p);
    }
    return 1;
}

/* C440 (#145, u2/u2_c437.c): gamesnd.c LeadHorn's Start3DTrackingSound(-1, SOUND_BANK_CARS, GetCarBankSample(model) * 3 + 2,
 * where, velocity) for Driver 1 car slot i: its model's Driver 2 horn (as step 6 picks it for traffic), C312's lead slot,
 * srcvolume 0, no civ extras. Requests come from c440_frame (CHI_C440; none while it is off). */
static int c440_take_req(void);
static void chi_c440_play(uint32_t i) {
    if (i < 1u || i > 22u) return;
    uint32_t model = psx_mod_read_byte(0x80098950u + 0x50u * (i - 1u) + 0x10u) & 7u;
    int bank = s_sx_map ? (int)s_sx_map[model] : 0;
    uint32_t hs = model == 5u ? (psx_mod_read_word(SFX_TAB + 16u * 28u + 4u) ? 28u : 25u) : sx_horn_slot_of_bank(bank);
    if (!hs) hs = 25u;
    int ok = c312_start_ex(s_c312[C312_LEAD].on ? C312_LEAD + 1 : C312_LEAD, i, hs, 0, 0);
    static int logged;
    if (logged < 40) { logged++; fprintf(stdout, "driver.chicago: C440 lead horn car %u model %u slot %u %s\n", (unsigned)i, (unsigned)model, (unsigned)hs, ok ? "keyed" : "not keyed (slot busy / no channel)"); }
}

/* C137 (user rule Q71, Analyst inventory NOTES "C137 sound inventory"): in a D2 city every Driver 1 sound that a Driver 2
 * sound replaces leaves SPU RAM. Driver 1's horns (bank 0 samples 6 / 7 / 8, 18,352 B contiguous; AI horn 0x800180D8 plays
 * entry 6 + (id & 3, 3 -> 2) on any voice, R1 entry 8 on channel 4) -> entries 6 / 7 / 8 point at the city's D2 civilian
 * horns (slots 25 / 24 / 26; entry 8 keeps an address of its own, the R1 detection below compares channel 4 with it) and
 * the freed block holds the city's D2 siren (car_sfx kind 3, 8 kHz loop) as entry 4 = Driver 1's siren (sample 4 dropped).
 * Driver 1's siren voice (0x8004CA5C) takes pitch arg car*4 - dying*48 + 0x1000 and volume -2000 - dying*30, dying = AI
 * record +0xD (0 while the cop runs; FUN_80017xxx counts it 1..125 once the cop is wrecked, the siren stops at 80) =
 * Driver 2's wrecked-cop wind-down (gamesnd.c: pitch 4096 - dying*48 + j*4, volume -3000 - dying*30, siren while dying < 75).
 * C169 (user 31.10.: "when a police car dies its siren has a different sound for ~2 s"): C137 had made both words constants
 * (pitch 0x1000, volume -2000), which also removed that wind-down. Now in a D2 city only the per-car detune (car*4) goes:
 * pitch arg = 0x1000 - dying*48 ('subu v1, zero, v0'), volume = Driver 1's own -2000 - dying*30 (original word). D1 cities:
 * untouched (bank 0 reloads from the disc, the code words go back). CHI_C137=0: off. Host-only (M8: the same SPU upload + 3
 * table entries + 2 code words from guest code at level load). */
#define SIREN_PITCH_PC   0x8004CCB4u   /* subu v1, v1, v0 -> subu v1, zero, v0 (C169) */
#define SIREN_PITCH_ORIG 0x00621823u
#define SIREN_PITCH_D2   0x00021823u
#define SIREN_VOL_PC     0x8004CC84u   /* subu a3, v0, a3 (kept: the wind-down volume, C169) */
#define SIREN_VOL_ORIG   0x00473823u
#define SIREN_VOL_D2     0x00473823u
static uint32_t s_siren_addr;                          /* SPU address of the D2 siren in entry 4 (0 = none) */
static int s_bank4_skip;                                /* C137 step 2: bank 4 not loaded (D2 Take a Ride) */
static int c137_on(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C137"); on = !(e && *e == '0'); }
    return on;
}
static void siren_words(int d2) {
    static const uint32_t w[2][3] = { { SIREN_PITCH_PC, SIREN_PITCH_ORIG, SIREN_PITCH_D2 },
                                      { SIREN_VOL_PC, SIREN_VOL_ORIG, SIREN_VOL_D2 } };
    for (int i = 0; i < 2; i++) {
        uint32_t cur = psx_mod_read_word(w[i][0]), want = w[i][d2 ? 2 : 1];
        if (i == 1) want = c650_siren_vol_word(want);   /* C650 (#216): police buses = no siren (CHI_C650, default off) */
        if (cur != want && (cur == w[i][1] || cur == w[i][2] || (i == 1 && cur == C650_SIREN_MUTE))) psx_mod_write_code_word(w[i][0], want);
    }
}
/* step 1 of a fresh bank 0 in a D2 city (the civilian horns are in slots 24-26 by now) */
static void c137_bank0(uint8_t* spu) {
    s_siren_addr = 0;
    c504_keep_d1_siren(spu);                            /* C504 (#176): Driver 1's siren (entry 4) before it is replaced */
    if (!c137_on()) return;
    uint32_t e[3], z[3];
    for (uint32_t k = 0; k < 3u; k++) { e[k] = psx_mod_read_word(SFX_TAB + 16u * (6u + k)); z[k] = psx_mod_read_word(SFX_TAB + 16u * (6u + k) + 4u); }
    int hole = e[0] && z[0] && e[1] == e[0] + z[0] && e[2] == e[1] + z[1] && z[2] && e[2] + z[2] <= 0x80000u;
    static const uint32_t src[3] = { 25u, 24u, 26u };
    int horns = 0;
    for (uint32_t k = 0; k < 3u; k++) {
        uint32_t sl = psx_mod_read_word(SFX_TAB + 16u * src[k]) ? src[k] : 25u;
        if (!psx_mod_read_word(SFX_TAB + 16u * sl)) continue;
        for (uint32_t w = 0; w < 4u; w++)
            psx_mod_write_word(SFX_TAB + 16u * (6u + k) + 4u * w, psx_mod_read_word(SFX_TAB + 16u * sl + 4u * w));
        horns++;
    }
    int is = -1;
    for (int i = 0; i < s_sx_n; i++) if (s_sx[i].kind == 3) { is = i; break; }
    if (horns == 3 && hole && is >= 0 && (uint32_t)s_sx[is].size <= e[2] + z[2] - e[0]) {
        sx_put(spu, is, e[0], 4u);
        s_siren_addr = e[0];
    }
    fprintf(stdout, "driver.chicago: C137 D1 horns -> D2 civilian horns (%d of 3); D2 siren %s (bank %d, %d B at SPU 0x%05X, "
                    "D1 horn block %u B)\n", horns, s_siren_addr ? "in entry 4" : "not loaded", is >= 0 ? s_sx[is].bank : -1,
            is >= 0 ? s_sx[is].size : 0, e[0], hole ? e[2] + z[2] - e[0] : 0u);
}

static void civ_time_select(void) {
    int t = s_chi_night ? 1 : 0;
    if (t == s_civ_t) return;
    s_civ_t = t;
    int nd = t && s_t_dmg_civ_n[1], nl = t && s_t_dmg_lvl_n[1], nw = t && s_t_car_whl_n[1];
    memcpy(s_dmg_civ, s_t_dmg_civ[nd], sizeof s_dmg_civ); s_dmg_civ_n = s_t_dmg_civ_n[nd];
    memcpy(s_dmg_lvl, s_t_dmg_lvl[nl], sizeof s_dmg_lvl); s_dmg_lvl_n = s_t_dmg_lvl_n[nl];
    memcpy(s_car_whl, s_t_car_whl[nw], sizeof s_car_whl); s_car_whl_n = s_t_car_whl_n[nw];
    if (s_sx_map_day) { s_sx_map = t && s_sx_map_night_ok ? s_sx_map_night : s_sx_map_day; sx_civ_banks(); }
    if (nd || nl || nw || (t && s_sx_map_night_ok))
        fprintf(stdout, "driver.chicago: C147 night civilian set (damage %d, levels %d, wheels %d, sound map %d)\n", nd, nl, nw, t && s_sx_map_night_ok);
}
/* C583 (Infrastructure #193 20.11., user probe 55: 'a Driver 1 car in a Driver 2 map plays a wrong engine sound', snapshot
 * 011141 = the 1978 Chevrolet C10 pickup in Havana Survival; CHI_C583=1, runtime getenv, default OFF): Q83 puts a Driver 1
 * pack's own engine + idle (bank 201 22 kHz, else 200 11 kHz: 28,864 + 7,712 B) as ONE pair into the music block's tail or
 * the freed mission block. In a driving game (Survival, Pursuit ... = bank 4 loaded: mission block 0 B free) with a long
 * Driver 2 song (tail 16,144 B) neither fits and slots 1 / 2 stay on the city's Driver 2 player bank (Havana: a Driver 2
 * civilian engine) = the wrong engine. Fix: engine and idle placed SEPARATELY (any order of fit) into the music tail, the
 * mission block's free top (below the reserve for the special) and the game-free window between the mission bank's end
 * (bank 4 + 0x21800) and the reverb work area (0x1F801DA2 x 8; C582: never cleared, only stale data there); in the on-foot
 * missions (Take a Ride 0x78..0x7E incl. the Driver 2 maps, = c204_plugin.c k_onfoot_missions) Tanner's bank keeps the top
 * 12 KB of that window. Driver 2 keeps every player car's bank resident; a Driver 1 car's own sound in a Driver 2 map is our
 * rule (Q83, beyond Driver 2). Host-only (M8: the same SPU uploads from guest code at the level start). */
static int c583_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C583"); v = e && *e == '1'; } return v; }
static int c583_place(uint8_t* spu, const int cands[2], int pbank, uint32_t resv) {
    uint32_t b4 = psx_mod_read_word(SFX_BANK_BASE + 16u), top = (spu_read(0x1F801DA2u) & 0xFFFFu) * 8u;
    uint32_t m = psx_mod_read_word(0x80096808u);
    uint32_t r_lo[3], r_hi[3];
    r_lo[0] = s_sx_reg[0][0]; r_hi[0] = s_sx_reg[0][1];                                    /* music tail */
    r_lo[1] = s_sx_reg[1][1] ? s_sx_reg[1][0] + resv : 0u; r_hi[1] = s_sx_reg[1][1];        /* mission block (from the top) */
    if (r_lo[1] > r_hi[1]) r_lo[1] = r_hi[1] = 0;
    r_lo[2] = b4 ? b4 + 0x21800u : 0u; r_hi[2] = top > 0x80000u ? 0x80000u : top;            /* game-free window */
    if (m >= 0x78u && m <= 0x7Eu) r_hi[2] = r_hi[2] > 12032u ? (r_hi[2] - 12032u) & ~15u : 0u;   /* Tanner's slot (C582) */
    if (!b4 || r_lo[2] >= r_hi[2] || r_hi[2] > 0x80000u) r_lo[2] = r_hi[2] = 0;
    for (int c = 0; c < 2; c++) {
        if (c == 1 && cands[1] == cands[0]) break;
        int b = cands[c], ie = sx_find(b, 0), ii = sx_find(b, 1), ih = sx_find(b, 2);
        if (ih < 0) ih = sx_find(pbank, 2);
        if (ie < 0 || ii < 0) continue;
        uint32_t lo[3], hi[3], at[2] = { 0, 0 }, sz[2] = { ((uint32_t)s_sx[ie].size + 15u) & ~15u, ((uint32_t)s_sx[ii].size + 15u) & ~15u };
        int rg[2] = { -1, -1 };
        memcpy(lo, r_lo, sizeof lo); memcpy(hi, r_hi, sizeof hi);
        for (int k = 0; k < 2; k++)                                           /* engine first (the larger), then idle */
            for (int r = 0; r < 3 && !at[k]; r++) {
                if (!hi[r] || hi[r] - lo[r] < sz[k]) continue;
                if (r == 1) { at[k] = (hi[r] - sz[k]) & ~15u; hi[r] = at[k]; }   /* the mission block fills from its top */
                else { at[k] = lo[r]; lo[r] += sz[k]; }
                rg[k] = r;
            }
        if (!at[0] || !at[1]) {
            fprintf(stdout, "driver.chicago: C583 player car sound bank %d does not fit split either (engine %u, idle %u; tail %u, "
                    "mission %u, window %u B)\n", b, (unsigned)sz[0], (unsigned)sz[1], (unsigned)(r_hi[0] - r_lo[0]),
                    (unsigned)(r_hi[1] - r_lo[1]), (unsigned)(r_hi[2] - r_lo[2]));
            continue;
        }
        sx_put(spu, ie, at[0], 1u);
        sx_put(spu, ii, at[1], 2u);
        uint32_t ha = psx_mod_read_word(SFX_TAB + 16u * 27u);
        if (ih >= 0 && ha) sx_put(spu, ih, ha, 27u);
        sx_restart(0u, 1u); sx_restart(1u, 2u);
        uint32_t pm = 0;                                                     /* the lowest mission-block byte we use */
        for (int k = 0; k < 2; k++) if (rg[k] == 1 && (!pm || at[k] < pm)) pm = at[k];
        s_sx_pmis = pm;
        static const char* const rn[3] = { "music tail", "mission block", "free window" };
        fprintf(stdout, "driver.chicago: C583 player car sound: bank %d (%d Hz) engine at SPU 0x%05X (%s), idle at 0x%05X (%s)\n",
                b, (int)s_sx[ie].rate, (unsigned)at[0], rn[rg[0]], (unsigned)at[1], rn[rg[1]]);
        return 1;
    }
    return 0;
}
static void sfx_v2_vblank(void) {
    uint8_t* spu = spu_get_ram_ptr();
    civ_time_select();
    if (!spu || !sx_parse()) return;
    {   /* C127: is a game frame running (frame counter moved within 8 vblanks)? */
        static uint32_t last_fc, vb, last_move;
        uint32_t fc = psx_mod_read_word(0x800970D8u);
        vb++;
        /* C216: a new level's counter restart (0 after the last level's thousands) is not a running frame: the player
         * engine was placed while the load still refilled the music block (2nd Chicago visit: engine bytes at 0x3CD60 replaced,
         * no engine sound). Only a small step forward counts. */
        if (fc != last_fc) { if (!chi_c216_on() || (fc > last_fc && fc - last_fc <= 8u)) last_move = vb; last_fc = fc; }
        s_sx_live = vb - last_move <= 8u;
    }
    uint32_t a1 = psx_mod_read_word(SFX_TAB + 16u), sz1 = psx_mod_read_word(SFX_TAB + 20u);
    uint32_t a2 = psx_mod_read_word(SFX_TAB + 32u), sz2 = psx_mod_read_word(SFX_TAB + 36u);
    uint32_t base0 = psx_mod_read_word(SFX_BANK_BASE);
    /* 1. a freshly (completely) loaded Driver 1 bank 0: civilian engines / idles / horns into samples 1-2's space */
    /* (Driver 1's untouched table = a fresh load, also on every later level load: no "done" address check) */
    if (sz1 == 57744u && sz2 == 15440u && a1 == base0 + 0x3710u && a2 == a1 + sz1 && a1 + sz1 + sz2 <= 0x80000u) {
        uint32_t at = a1, lim = a1 + sz1 + sz2, ok = 1;
        const int civ_banks[3] = { s_civ_bank[0], s_civ_bank[1], s_civ_bank[2] };   /* C121: the set's own banks */
        static const int order[3] = { 0, 1, 2 };
        for (int kk = 0; kk < 3 && ok; kk++)
            for (int kind = 0, k = order[kk]; kind < 3 && ok && civ_banks[k]; kind++) {
                int i = sx_find(civ_banks[k], kind);
                if (i < 0) continue;
                uint32_t slot = kind == 2 ? sx_horn_slot_of_bank(civ_banks[k]) : sx_engine_slot_of_bank(civ_banks[k]) + (uint32_t)kind;
                if (at + (uint32_t)s_sx[i].size > lim) { ok = 0; break; }
                sx_put(spu, i, at, slot);
                at = (at + (uint32_t)s_sx[i].size + 15u) & ~15u;
            }
        /* player / special horns: reserved behind them (the largest horn each) */
        uint32_t hmax = 0;
        for (int i = 0; i < s_sx_n; i++) if (s_sx[i].kind == 2 && (uint32_t)s_sx[i].size > hmax) hmax = (uint32_t)s_sx[i].size;
        hmax = (hmax + 15u) & ~15u;
        s_sx_reg[0][0] = s_sx_reg[0][1] = s_sx_reg[1][0] = s_sx_reg[1][1] = 0; s_sx_pmis = 0;
        static uint32_t horn_at[2];
        horn_at[0] = at; horn_at[1] = at + hmax;
        if (!ok || horn_at[1] + hmax > lim) { horn_at[0] = horn_at[1] = 0; }
        psx_mod_write_word(SFX_TAB + 16u * 27u, horn_at[0]);  /* address only for now; size etc. when the slot loads */
        psx_mod_write_word(SFX_TAB + 16u * 28u, horn_at[1]);
        c137_bank0(spu);                                    /* C137: D1 horns out, D2 siren in */
        /* player engine / idle stay on Driver 2's bank 12 until the player slot is placed (slots 1 / 2 = 20 / 21) */
        for (uint32_t k = 0; k < 2u; k++)
            for (uint32_t w = 0; w < 4u; w++)
                psx_mod_write_word(SFX_TAB + 16u * (1u + k) + 4u * w, psx_mod_read_word(SFX_TAB + 16u * (20u + k) + 4u * w));
        for (uint32_t ch = 0; ch < 16u; ch++) {            /* voices already on Driver 1's samples 1 / 2 */
            uint32_t b = 0x800BD498u + 0x84u * ch, cur = psx_mod_read_word(b + 0x1Cu);
            if (cur == a1 || cur == a2) { psx_mod_write_word(b + 0x1Cu, 0u); sx_restart(ch, ch == 1u ? 2u : 1u); }
        }
        s_sx_done = base0 + 0x3710u; s_sx_player = 0xFFFFFFFFu; s_sx_spc = 0; s_sx_slot_ok = ok;
        s_c664 = 0;                                         /* C664 (#224): a fresh bank 0 = nothing of ours to restore */
        fprintf(stdout, "driver.chicago: R36 car sounds: civilian banks in SPU 0x%05X..0x%05X (horns reserved to 0x%05X)\n",
                a1, at, horn_at[1] + hmax);
    }
    if (!base0 || s_sx_done != base0 + 0x3710u) return;
    if (!s_sx_live) return;                              /* C127: the rest once the level runs (banks all loaded) */
    /* 2. the block tails (the music / mission banks are loaded by now) */
    uint32_t b2 = psx_mod_read_word(SFX_BANK_BASE + 8u), b3 = psx_mod_read_word(SFX_BANK_BASE + 12u), b4 = psx_mod_read_word(SFX_BANK_BASE + 16u);
    uint32_t m_end = sx_bank_end(2u), q_end = sx_bank_end(4u);
    if (!s_sx_reg[0][1] && m_end > b2 && b3 > m_end && b3 <= 0x80000u) {
        s_sx_reg[0][0] = (m_end + 15u) & ~15u; s_sx_reg[0][1] = b3;
        fprintf(stdout, "driver.chicago: R36 player engine / idle slot SPU 0x%05X..0x%05X (%u bytes)\n",
                s_sx_reg[0][0], b3, (unsigned)(b3 - s_sx_reg[0][0]));
    }
    uint32_t q_top = b4 + 0x21800u - (thunder_loaded() ? C175_RES : 0u);   /* C175: the thunder keeps the block's top */
    if (!s_sx_reg[1][1] && q_end > b4 && b4 + 0x21800u <= 0x80000u && q_end < q_top) { s_sx_reg[1][0] = (q_end + 15u) & ~15u; s_sx_reg[1][1] = q_top; }
    else if (!s_sx_reg[1][1] && !q_end && s_bank4_skip && b4 && b4 + 0x21800u <= 0x80000u) { s_sx_reg[1][0] = b4; s_sx_reg[1][1] = q_top; }   /* C137: no bank 4 */
    /* a later bank load into those blocks (beyond what we reserved) cancels the slot */
    if (s_sx_reg[0][1] && m_end > s_sx_reg[0][0]) { s_sx_reg[0][1] = 0; s_sx_player = 0xFFFFFFFFu; }
    if (s_sx_reg[1][1] && q_end > s_sx_reg[1][0]) { s_sx_reg[1][1] = 0; s_sx_spc = 0; }
    /* 3. the player's slot (choice -> bank) */
    uint32_t choice = psx_mod_read_word(0x8009683Cu) & 3u;
    int pbank = s_sx_map ? (int)s_sx_map[8u + choice] : 0;
    if (s_sx_pmis && !s_sx_reg[1][1]) { s_sx_pmis = 0; s_sx_player = 0xFFFFFFFFu; }   /* Q83: its block was reloaded */
    if (s_sx_player != choice && s_sx_reg[0][1] && pbank) {
        /* Q83 (user 01.11.): a Driver 1 pack (bank 200 + SND2 = bank 201) plays Driver 1's own engine / idle: 22050 Hz (201)
         * when it fits, else the 11 kHz pair (200); place: the music block's tail, else the top of the freed mission block
         * (C137: no bank 4 in a D2 Take a Ride) above a reserve for the largest special engine / idle of this set. Driver 2
         * banks: the music tail only, as before. Only the chosen car's samples are in SPU RAM. */
        int cands[2] = { pbank == 200 && sx_find(201, 0) >= 0 && sx_find(201, 1) >= 0 ? 201 : pbank, pbank }, placed = 0;
        uint32_t resv = 0;
        for (uint32_t sp = 0; s_sx_map && sp < 16u; sp++) {
            int b = (int)s_sx_map[12u + sp], e1 = b ? sx_find(b, 0) : -1, i1 = b ? sx_find(b, 1) : -1;
            uint32_t need = e1 >= 0 && i1 >= 0 ? ((((uint32_t)s_sx[e1].size + 15u) & ~15u) + (uint32_t)s_sx[i1].size + 15u) & ~15u : 0u;
            if (need > resv) resv = need;
        }
        uint32_t mfree = s_sx_reg[1][1] && s_sx_reg[1][1] > s_sx_reg[1][0] + resv ? s_sx_reg[1][1] - s_sx_reg[1][0] - resv : 0u;
        fprintf(stdout, "driver.chicago: Q83 SPU free for the player engine: music tail %u B, mission block %u B (special reserve %u B)\n",
                (unsigned)(s_sx_reg[0][1] - s_sx_reg[0][0]), (unsigned)mfree, (unsigned)resv);
        for (int c = 0; c < 2 && !placed; c++) {
            if (c == 1 && cands[1] == cands[0]) break;
            int b = cands[c], ie = sx_find(b, 0), ii = sx_find(b, 1), ih = sx_find(b, 2);
            if (ih < 0) ih = sx_find(pbank, 2);
            if (ie < 0 || ii < 0) continue;
            uint32_t need = (((uint32_t)s_sx[ie].size + 15u) & ~15u) + (uint32_t)s_sx[ii].size;
            uint32_t at = 0, where = 0;
            if (s_sx_reg[0][0] + need <= s_sx_reg[0][1]) at = s_sx_reg[0][0];
            else if (pbank == 200 && mfree >= ((need + 15u) & ~15u)) { at = (s_sx_reg[1][1] - need) & ~15u; where = 1; }
            if (!at) {
                fprintf(stdout, "driver.chicago: R36 player car sound bank %d does not fit: engine %d + idle %d bytes\n",
                        b, (int)s_sx[ie].size, (int)s_sx[ii].size);
                continue;
            }
            sx_put(spu, ie, at, 1u);
            sx_put(spu, ii, (at + (uint32_t)s_sx[ie].size + 15u) & ~15u, 2u);
            uint32_t ha = psx_mod_read_word(SFX_TAB + 16u * 27u);
            if (ih >= 0 && ha) sx_put(spu, ih, ha, 27u);
            sx_restart(0u, 1u); sx_restart(1u, 2u);
            s_sx_pmis = where ? at : 0u;
            placed = 1;
            fprintf(stdout, "driver.chicago: R36 player car sound: bank %d (choice %u, %d Hz, %s at SPU 0x%05X, %u B)\n", b, choice,
                    (int)s_sx[ie].rate, where ? "mission block" : "music tail", (unsigned)at, (unsigned)need);
        }
        if (!placed && pbank == 200 && c583_on()) placed = c583_place(spu, cands, pbank, resv);   /* C583: Driver 1 packs */
        s_sx_player = choice;
    }
    /* 4. the special's slot (follows the loaded special) */
    uint32_t sp = s_spc_cur & 15u;
    int sbank = s_sx_map && s_spc_cur ? (int)s_sx_map[12u + sp] : 0;
    if (s_sx_spc != s_spc_cur && s_sx_reg[1][1] && sbank) {
        int ie = sx_find(sbank, 0), ii = sx_find(sbank, 1), ih = sx_find(sbank, 2);
        uint32_t at = s_sx_reg[1][0];
        if (ie >= 0 && ii >= 0 && at + (((uint32_t)s_sx[ie].size + 15u) & ~15u) + (uint32_t)s_sx[ii].size <= (s_sx_pmis ? s_sx_pmis : s_sx_reg[1][1])) {
            sx_put(spu, ie, at, 22u);
            sx_put(spu, ii, (at + (uint32_t)s_sx[ie].size + 15u) & ~15u, 23u);
            uint32_t ha = psx_mod_read_word(SFX_TAB + 16u * 28u);
            if (ih >= 0 && ha) sx_put(spu, ih, ha, 28u);
            fprintf(stdout, "driver.chicago: R36 special %u car sound: Driver 2 bank %d\n", s_spc_cur, sbank);
        }
        s_sx_spc = s_spc_cur;
    }
    c664_bank(spu);                                      /* C664 (#224): ALL BUSES -> one shared bus sound bank (inert without CHI_C664) */
    /* 5. AI engine channels 7 / 8: the model of the car each one follows */
    for (uint32_t ch = 7; ch <= 8; ch++) {
        uint32_t base = 0x800BD498u + 0x84u * ch;
        uint32_t pos = psx_mod_read_word(base + 0x5Cu) | 0x80000000u;
        if (pos < 0x8009B16Cu || pos >= 0x8009B16Cu + 0x18Cu * 25u || (pos - 0x8009B16Cu) % 0x18Cu) continue;
        uint32_t car = (pos - 0x8009B16Cu) / 0x18Cu;
        if (car == 0u) continue;
        uint32_t model = psx_mod_read_byte(0x80098950u + 0x50u * (car - 1u) + 0x10u) & 7u;
        uint32_t slot = model == 5u ? (s_sx_spc && psx_mod_read_word(SFX_TAB + 16u * 22u) ? 22u : 20u)
                                    : sx_engine_slot_of_bank(s_sx_map ? (int)s_sx_map[model] : 12);
        if (!slot) slot = 20u;
        sx_restart(ch, slot);
    }
    c664_pitch();                                        /* C664 (#224): Driver 2's pitch range on channels 7 / 8 (inert without CHI_C664) */
    c688_pitch();                                        /* C688 (#241): HELL engine pitch where C664 does not act (inert without CHI_C688) */
    /* 7 (C83, user: the engine sounds "slightly different" from Driver 2): the player's engine pitch in Driver 2's range.
     * Driver 1 (FUN_0004DACC): pitch = rate (+0x44) x (scale (+0x52) x arg >> 12) / 44100, arg (+0x50) = revs / 4 -
     * vol / 128 + 1000 -> 0.23x .. 1.97x (burnout revs ~28300). Driver 2 (REDRIVER2 gamesnd.c): revs / 4 + revsvol / 64
     * + 1500, burnout revs 20160 -> ~0.35x .. 1.6x. Map: arg' = (arg - 1000) x 0.71 + 1414 (revs x 20160 / 28300,
     * revsvol / 64 ~ -86), applied through the channel's rate (one frame behind, like the game's own update); only while
     * channel 0 plays the Driver 2 player engine (slot 1). CHI_C83_PITCH=0: Driver 1's mapping. */
    {
        static int pitch_on = -1;
        if (pitch_on < 0) { const char* e = getenv("CHI_C83_PITCH"); pitch_on = !(e && *e == '0'); }
        uint32_t c0 = 0x800BD498u, e1 = SFX_TAB + 16u, smp = psx_mod_read_word(e1), base = psx_mod_read_word(e1 + 12u);
        int32_t arg = (int16_t)psx_mod_read_half(c0 + 0x50u);
        /* C242 (Infrastructure #57 08.11., user probe 44: 'a Driver 1 car in a Driver 2 map sounds lower pitched than in Driver 1
         * maps'): this Driver 2 rev -> pitch map also ran when the player's car is a Driver 1 car (a Driver 1 pack / the demo
         * Buick: R36 puts Driver 1's own engine into slot 1 = bank 200 / 201), squeezing its pitch to 0.71 x the revs (high revs
         * ~0.67 x Driver 1's). A Driver 1 car keeps Driver 1's FUN_0004DACC curve (rate = the sample's own) in every map; a
         * taken Driver 2 car (C204) keeps Driver 2's. CHI_C242=0: off. */
        static int c242 = -1;
        if (c242 < 0) { const char* e = getenv("CHI_C242"); c242 = !(e && *e == '0'); }   /* default on (tested 08.11.) */
        int d1car = c242 && pack_active() && pack_game() == 1 && chi_c204_player_model() == 0;
        if (d1car && smp && base && psx_mod_read_word(c0 + 0x1Cu) == smp && psx_mod_read_word(c0 + 0x44u) != base)
            psx_mod_write_word(c0 + 0x44u, base);           /* the sample's own rate back (Driver 1's mapping) */
        if (d1car) c693_idle(2u);                       /* C693 (#243): the demo Buick's idle pitch (CHI_C693, default off) */
        if (c692_d2map(d1car)) { }                       /* C692 (#243): Driver 2's gear / revs model drives channels 0 / 1 (CHI_C692) */
        else if (pitch_on && !d1car && smp && base && psx_mod_read_word(c0 + 0x1Cu) == smp && arg > 0x80) {
            int32_t a2 = (arg - 1000) * 71 / 100 + 1414;
            if (a2 < 1300) a2 = 1300;
            uint32_t rate = (uint32_t)((uint64_t)base * (uint32_t)a2 / (uint32_t)arg);
            if (psx_mod_read_word(c0 + 0x44u) != rate) psx_mod_write_word(c0 + 0x44u, rate);
        }
    }
    /* 6. horns. Driver 1's own horn: R1 starts bank 0 sample 8 on channel 4 (FUN_0004D740, every 11 frames while held);
     * that channel is retargeted to the player car's Driver 2 horn. Civilians honk at the player like Driver 2's
     * civ_ai (horn to the player) on the same voice while the player is not honking. */
    uint32_t c4 = 0x800BD498u + 0x84u * 4u, c4a = psx_mod_read_word(c4 + 0x1Cu);
    uint32_t s8 = psx_mod_read_word(SFX_TAB + 16u * 8u);
    uint32_t phs = psx_mod_read_word(SFX_TAB + 16u * 27u + 4u) ? 27u : 25u, pha = psx_mod_read_word(SFX_TAB + 16u * phs);
    static uint32_t horn_busy, cool[23], tick;
    tick++;
    int c312 = c312_on();
    if (c312) c312_update();                                 /* C312: the traffic horns' 3D volume / pan / Doppler */
    if (c312) { int k440 = c440_take_req(); if (k440 > 0) chi_c440_play((uint32_t)k440); }   /* C440 (#145): LeadHorn (CHI_C440) */
    uint32_t endx = spu_read(0x1F801D9Cu) & (1u << 4);
    horn_hold_vblank(pha);                                   /* C191: whole horn, then Driver 2's restart */
    if (c4a && s8 && c4a == s8) { sx_restart(4u, phs); horn_busy = 1u; return; }      /* the player's horn */
    if (!c312 && c4a && c4a != s8 && c4a != pha && !horn_busy) return;     /* channel 4 holds something else (two players) */
    if (horn_busy && endx) horn_busy = 0;
    int32_t px = fr32(0x8009B0BCu), pz = fr32(0x8009B0C4u);
    if (c312 ? ((tick & 7u) || c312_free_slot() < 0) : (horn_busy || (tick & 7u))) return;   /* C312: two horns, beside the player's */
    /* a civilian closing on the player ahead of it honks (Driver 2 civ_ai: horn to the player), max one at a time */
    for (uint32_t i = 1; i < 23u; i++) {
        if (cool[i]) { cool[i] = cool[i] > 8u ? cool[i] - 8u : 0u; continue; }
        uint32_t car = 0x8009B0A4u + 0x18Cu * i, rec = 0x80098950u + 0x50u * (i - 1u);
        int32_t cx = fr32(car + 0x18u), cz = fr32(car + 0x20u);
        if (!(cx | cz)) continue;
        if (c312 && c312_busy(i)) continue;                  /* C312: horncarflag (one horn per car) */
        uint32_t model = psx_mod_read_byte(rec + 0x10u) & 7u;
        if (model == 0u || (model == 1u && psx_mod_read_byte(car + 0x12Eu) == 1u)) continue;   /* C143: patrol cops honk
                                                             * (D2 civ_ai), pursuing ones run their siren */
        int d2h = c129_horn_state(i);                        /* C129: Driver 2's own rule for the cars it drives */
        if (d2h < 0 && chi_c204_horn_state((int)i)) d2h = 1;   /* C204 (i): a Driver 1-driven car blocked by Tanner on foot */
        if (d2h == 0) continue;
        int32_t dx = px - cx, dz = pz - cz;
        int64_t d2 = (int64_t)dx * dx + (int64_t)dz * dz;
        if (d2h < 0) {                                       /* Driver 1's cars: closing on the player ahead of them */
            if (d2 > (int64_t)1800 * 1800 || d2 < (int64_t)300 * 300) continue;
            int32_t fx = (int16_t)psx_mod_read_half(car + 4u + 4u), fz = (int16_t)psx_mod_read_half(car + 4u + 16u);   /* forward (m02, m22) */
            double dist = sqrt((double)d2), ahead = ((double)dx * fx + (double)dz * fz) / (4096.0 * dist);
            int32_t vx = fr32(car + 0x40u), vz = fr32(car + 0x48u);
            double sp = sqrt((double)vx * vx + (double)vz * vz) / 4096.0;
            if (ahead < 0.85 || sp < 4.0) continue;              /* the player right in front, the civilian still moving */
            if ((rand() & 3) != 0) { cool[i] = 60u; continue; }
        }
        int bank = s_sx_map ? (int)s_sx_map[model] : 0;
        uint32_t hs = model == 5u ? (psx_mod_read_word(SFX_TAB + 16u * 28u + 4u) ? 28u : 25u) : sx_horn_slot_of_bank(bank);
        if (!hs) hs = 25u;
        if (c312) {                                          /* C312: Driver 2's tracked horn on a free channel */
            if (!c312_start(i, hs)) break;
            cool[i] = d2h > 0 ? 0u : 300u;                   /* Driver 2: again once its channel time (+ Random2 % 30) ran out */
            if (d2h > 0) s_c129_honks++;
            if (c312_free_slot() < 0) break;
            continue;
        }
        int32_t cxm = fr32(0x8009D768u), czm = fr32(0x8009D770u);
        double dc = sqrt((double)(cx - cxm) * (cx - cxm) + (double)(cz - czm) * (cz - czm));
        int32_t vol = (int32_t)(0x2800 * (1.0 - dc / 9000.0));
        if (vol < 0x400) continue;
        sx_horn_play(hs, vol); horn_busy = 2u;
        cool[i] = d2h > 0 ? 8u + (uint32_t)(rand() % 30) : 300u;  /* Driver 2: honks again after its horn (+ 0..29 frames) */
        if (d2h > 0) s_c129_honks++;
        break;
    }
}

/* C137 step 2 (Strategy 30.10., user rule: only sound data that is used stays loaded): Take a Ride never starts a bank 4
 * sample in a D2 city (NOTES "C137 step 2": static start-site list + traced runs), so its VOICES lump (117 KB) is not read
 * there. FUN_0004c29c (level sound load) picks bank 4's lump from the byte pairs (mission threshold, lump) at 0x8008A96C,
 * first pair with threshold >= mission; Take a Ride 0x7C lands on (0xAE, 0) whose lump byte 0x8008A985 becomes 0xFF (= no
 * bank 4: no CD read, no SPU upload) only while a D2 city runs mission 0x7C; 0x00 again for anything else (D1 cities,
 * missions, future D2 missions keep the mission-script path). The stale bank 4 table of the previous level is cleared
 * (rate 0: FUN_0004d968 then plays nothing). The freed mission block (0x21800 B) is the special engine's region and the
 * reserve. Exe DATA only (no code word). CHI_C137_BANK4=0: off. Host-only (M8: the same byte from guest code). */
/* C276 (Infrastructure #82 09.11., user probe 45: 'a traffic car blocked by Tanner on foot must honk, in all maps'): in the
 * Driver 2 cities step 6 of sfx_v2_vblank plays Driver 2's horn rule (civ_ai.c SetUpCivCollFlags: horn to Tanner while not
 * THRUST_STOP; again after the horn + Random2 % 30 frames) for C129 cars and, through chi_c204_horn_state, for Driver 1-driven
 * ones; runner c276_honk: Chicago 6-22, Havana 27, Vegas 14, Rio 15 horn key-ons. Driver 1 cities never reach step 6 (no D2
 * sound set), so a car Tanner blocks there (C204 foot_traffic stops it) stayed silent (Miami / NY / LA: 0). Here: the same
 * rule with Driver 1's own AI horn (bank 0 entry 6 + (record & 3, 3 -> 2), as 0x800180D8) on voice 4 (the R1 horn voice,
 * free while Tanner is on foot), volume by camera distance as step 6. Only while chi_c204_horn_state says a car is blocked
 * by Tanner (= the on-foot option on, Tanner out) -> classic Driver 1 untouched. CHI_C276 (runtime, default ON since #82 tests, =0 off;
 * tested). Host-only (M8: a guest horn call from foot_traffic's guest version). */
static void c276_d1_horn_vblank(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C276"); on = !(e && *e == '0'); }   /* default ON since #82's tests (09.11.) */
    if (!on || chicago_active() || !psx_mod_game_started()) return;
    static uint32_t cool[23], tick, busy;
    tick++;
    if (busy) { if (spu_read(0x1F801D9Cu) & (1u << 4)) busy = 0; else return; }
    if (tick & 7u) return;
    for (uint32_t i = 1; i < 23u; i++) {
        if (cool[i]) { cool[i] = cool[i] > 8u ? cool[i] - 8u : 0u; continue; }
        if (!chi_c204_horn_state((int)i)) continue;
        uint32_t car = 0x8009B0A4u + 0x18Cu * i;
        int32_t cx = fr32(car + 0x18u), cz = fr32(car + 0x20u);
        if (!(cx | cz)) continue;
        uint32_t k = (i - 1u) & 3u, slot = 6u + (k == 3u ? 2u : k);
        int32_t cxm = fr32(0x8009D768u), czm = fr32(0x8009D770u);
        double dc = sqrt((double)(cx - cxm) * (cx - cxm) + (double)(cz - czm) * (cz - czm));
        int32_t vol = (int32_t)(0x2800 * (1.0 - dc / 9000.0));
        if (vol < 0x400) continue;
        sx_horn_play(slot, vol); busy = 1u;
        cool[i] = 8u + (uint32_t)(rand() % 30);          /* Driver 2: again after its horn (+ 0..29 frames) */
        s_c129_honks++;
        break;
    }
}
#define TAR_BANK4_LUMP 0x8008A985u
static void c137_bank4_vblank(void) {
    static int en = -1;
    if (en < 0) { const char* e = getenv("CHI_C137_BANK4"); en = c137_on() && !(e && *e == '0'); }
    int skip = en && s_slot_enabled && chicago_active() && psx_mod_read_word(MISSION_NUMBER) == 0x7Cu;
    uint32_t cur = psx_mod_read_byte(TAR_BANK4_LUMP), want = skip ? 0xFFu : 0x00u;
    if (cur != want && (cur == 0x00u || cur == 0xFFu) && psx_mod_read_byte(TAR_BANK4_LUMP - 1u) == 0xAEu)
        psx_mod_write_byte(TAR_BANK4_LUMP, want);
    s_bank4_skip = skip;
    if (skip && psx_mod_read_word(SFX_TAB + 0x200u * 4u))
        for (uint32_t k = 0; k < 32u * 4u; k++) psx_mod_write_word(SFX_TAB + 0x200u * 4u + 4u * k, 0u);
}
/* C143 (user: horns per car model as in Driver 2; Analyst NOTES "C143 horn mapping"): the exe's AI horn (c143_patches,
 * 0x80018084..A4) plays bank 0 entry 6 + HORN[model * 32 + record id] (zero block 0x80093648, 256 bytes; all zero = entry
 * 6 everywhere). Written every vblank (the zero block is cleared at boot): Driver 1 cities / no D2 horns loaded = Driver
 * 1's id rule (id & 3: 0 / 1 / 2 / 2 -> entries 6 / 7 / 8 / 8, unchanged); a D2 city with its horns in SPU = per model:
 * the horn slot of the model's bank (cop = model 1 = the slot-2 civilian's bank once the data map says so, Driver 2), the
 * special 28, else 25 (minus 6). Host-only for now (M8: the same table written by guest code at level load). */
#define C143_TAB 0x80093648u
static void c143_horn_table(void) {
    int d2 = chicago_active() && s_sx_map && psx_mod_read_word(SFX_TAB + 16u * 25u) != 0u && s_sx_done != 0u;
    static uint8_t t[256];
    for (uint32_t m = 0; m < 8u; m++) {
        uint32_t hs = 25u;
        if (d2) {
            if (m == 5u) hs = psx_mod_read_word(SFX_TAB + 16u * 28u + 4u) ? 28u : 25u;
            else if (m >= 1u && m <= 4u) { uint32_t h = sx_horn_slot_of_bank((int)s_sx_map[m]); if (h) hs = h; }
        }
        for (uint32_t id = 0; id < 32u; id++)
            t[m * 32u + id] = (uint8_t)(d2 ? hs - 6u : ((id & 3u) == 3u ? 2u : (id & 3u)));
    }
    for (uint32_t k = 0; k < 64u; k++) {
        uint32_t w; memcpy(&w, t + 4u * k, 4);
        if (psx_mod_read_word(C143_TAB + 4u * k) != w) psx_mod_write_word(C143_TAB + 4u * k, w);
    }
}
/* C137 step 2 diagnostic (CHI_C137_TRACE=1, off by default): which bank / sample each of the 16 logical channels starts.
 * Every start (FUN_0004d968, all 4 callers) stores the sample's SPU address in the channel attr (+0x1C), which stays there
 * until the channel's next start, so a per-vblank compare also catches the shortest samples. Logs each (bank, sample)
 * the first time and a count summary every 60 s. */
static void c137_trace_vblank(void) {
    static int en = -1;
    if (en < 0) { const char* e = getenv("CHI_C137_TRACE"); en = e && *e == '1'; }
    if (!en) return;
    static uint32_t last[16], vb, cnt[5][32];
    for (uint32_t ch = 0; ch < 16u; ch++) {
        uint32_t a = psx_mod_read_word(0x800BD498u + 0x84u * ch + 0x1Cu);
        if (!a || a == last[ch]) continue;
        last[ch] = a;
        int fb = -1, fk = -1;
        for (uint32_t b = 0; b < 5u && fb < 0; b++)
            for (uint32_t k = 0; k < 32u; k++)
                if (psx_mod_read_word(SFX_TAB + 0x200u * b + 16u * k) == a) { fb = (int)b; fk = (int)k; break; }
        if (fb < 0) { fprintf(stdout, "driver.chicago: C137 trace: ch %u addr 0x%05X (no table entry)\n", ch, a); continue; }
        if (!cnt[fb][fk]++)
            fprintf(stdout, "driver.chicago: C137 trace: first bank %d sample %d (ch %u, addr 0x%05X, CITY %u)\n", fb, fk, ch, a,
                    psx_mod_read_word(CITY_WORD));
    }
    if (++vb % 3600u == 0u) {
        char buf[512]; int n = 0;
        for (int b = 0; b < 5; b++) for (int k = 0; k < 32; k++)
            if (cnt[b][k] && n < 480) n += snprintf(buf + n, sizeof buf - (size_t)n, " %d/%d:%u", b, k, cnt[b][k]);
        fprintf(stdout, "driver.chicago: C137 trace summary (bank/sample:starts):%s\n", n ? buf : " none");
    }
}
/* C581 (Infrastructure #193 20.11., user probe 55: 'in the Driver 2 maps with a Driver 1 car the full-damage impact sound does not
 * play at all or stops halfway'; CHI_C581=1, runtime getenv, default OFF). Measured (NOTES '#193'): Driver 1 sounds a crash only
 * above its own impact thresholds (StepOneCar 0x8001DCB8 wall > 30000, GlobalTimeStep 0x8001C960 car-car > 0x3555: bank 0
 * s0 on channel 2), so the impact that fills the damage bar can be silent; and the wreck's pause / game over mutes every voice
 * (FUN_8004DF28 / DE58: SpuSetVoiceAttr volume 0 per channel mask) and keys them off (FUN_8004E170: SpuSetKey(0, channel mask),
 * one channel per VSync) while the crash still plays. Driver 2 (REDRIVER2 gamesnd.c CollisionSound): every impact >= 25 plays a
 * collision sound (Start3DSoundVolPitch(chan, SOUND_BANK_SFX, 4 / 5 / 6, car, -2750, impact % 1024 + 3584), crash_timer 2
 * frames). Here, Driver 2 maps only, per vblank (no new entry hook): (1) a player damage rise of >= CHI_C581_MIN (default 100)
 * in a game frame with no channel-2 crash key-on in the last 2 game frames (Driver 1's own key-on = the voice's ENDX bit going
 * 1 -> 0) keys the crash sample on channel 2 (Driver 2's -2750 / pitch rule, no tracking); (2) once the car is wrecked (damage
 * >= max) while that voice still plays, channel 2's voice mask word (channel struct +0) is 0 until the voice reaches its end
 * (ENDX) or 160 vblanks: Driver 1's pause mute and StopAll then pass over it; afterwards the mask comes back and the voice is
 * keyed off (what Driver 1 asked for); while held, the wreck's game-over countdown (0x800C6F04 + 0x110) does not reach 0, so
 * the pause menu's SpuSetMute(1) comes after the crash. Host-only (M8: the same in guest code: a damage delta check in the sound update + a mask
 * skip in StopAll / the pause mute). */
#include "chicago/c731/c731_pitch.c"   /* C731 (#275): walls / objects keep Driver 1's crash pitch (CHI_C731, default off) */
static int c581_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C581"); v = e && *e == '1'; } return v; }
static int c581_log(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C581_LOG"); v = e && *e == '1'; } return v; }
#define C581_CH2 (0x800BD498u + 0x84u * 2u)
static uint32_t s581_fc, s581_dmg, s581_last_key_fc, s581_mask, s581_hold_vb, s581_prev_end = 1u;
static int s581_hold;
static uint32_t c581_voice(void) {
    uint32_t mask = (s581_hold ? s581_mask : psx_mod_read_word(C581_CH2)) & 0xFFFFFFu, v = 0;
    while (v < 24u && !(mask & (1u << v))) v++;
    return v;
}
static uint32_t c581_ended(uint32_t v) {
    uint32_t endx = (spu_read(0x1F801D9Cu) & 0xFFFFu) | ((spu_read(0x1F801D9Eu) & 0xFFu) << 16);
    return v < 24u ? (endx >> v) & 1u : 1u;
}
static void c581_release(const char* why) {
    if (!s581_hold) return;
    s581_hold = 0;
    if (s581_mask) {
        psx_mod_write_word(C581_CH2, s581_mask);
        spu_write(0x1F801D8Cu, s581_mask & 0xFFFFu); spu_write(0x1F801D8Eu, (s581_mask >> 16) & 0xFFu);
    }
    fprintf(stdout, "driver.chicago: C581 vb %u channel 2 released (%s)\n", (unsigned)psx_mod_read_word(0x80095250u), why);
    s581_mask = 0;
}
static void c581_keyon(uint32_t v, uint32_t impact) {
    uint32_t addr = psx_mod_read_word(SFX_TAB), size = psx_mod_read_word(SFX_TAB + 4u), rate = psx_mod_read_word(SFX_TAB + 12u);
    if (!addr || !size || !rate || v >= 24u) return;
    int32_t lx = (int32_t)psx_mod_read_word(0x800BDCD8u), ly = (int32_t)psx_mod_read_word(0x800BDCDCu), lz = (int32_t)psx_mod_read_word(0x800BDCE0u);
    int64_t dx = (int32_t)psx_mod_read_word(0x8009B0A4u + 0x18u) - lx, dy = -(int32_t)psx_mod_read_word(0x8009B0A4u + 0x1Cu) + ly,
            dz = (int32_t)psx_mod_read_word(0x8009B0A4u + 0x20u) - lz;
    int32_t d = (int32_t)sqrt((double)(dx * dx + dy * dy + dz * dz)), f;
    if (d < 0x400) d = 0x400;
    f = 0x914000 / (d + 0x514);                                 /* Driver 1's 3D volume (FUN_8004E67C, as C204's Tanner sounds) */
    int32_t vv = (f * (10000 - 2750)) >> 12;                    /* Driver 2 CollisionSound: -2750 */
    if (vv < 0) vv = 0; else if (vv > 10000) vv = 10000;
    uint32_t out = (uint32_t)(((vv + (vv >> 7) + (vv >> 3) + (vv >> 1)) * (int32_t)psx_mod_read_word(0x80096C7Cu)) >> 14);
    if (out > 0x3FFFu) out = 0x3FFFu;
    uint32_t pitch = c731_pitch(impact % 1024u + 3584u);        /* Driver 2: impact - (impact / 1024) * 1024 + 3584 (C731: walls = Driver 1) */
    uint32_t p = rate * pitch / 44100u;
    if (p > 0x3FFFu) p = 0x3FFFu;
    uint32_t per = (rate * pitch >> 12) / 60u;
    spu_write(v < 16u ? 0x1F801D8Cu : 0x1F801D8Eu, 1u << (v & 15u));
    psx_mod_write_word(C581_CH2 + 0x5Cu, 0u);
    psx_mod_write_byte(C581_CH2 + 0x40u, 0u);
    psx_mod_write_half(C581_CH2 + 0x42u, (uint16_t)(per ? (size * 2u / per > 0xFFFFu ? 0xFFFFu : size * 2u / per) : 60u));
    psx_mod_write_word(C581_CH2 + 0x1Cu, addr);
    uint32_t vr = 0x1F801C00u + 16u * v;
    spu_write(vr + 0u, out); spu_write(vr + 2u, out);
    spu_write(vr + 4u, p);
    spu_write(vr + 6u, (addr >> 3) & 0xFFFFu);
    spu_write(v < 16u ? 0x1F801D88u : 0x1F801D8Au, 1u << (v & 15u));
    fprintf(stdout, "driver.chicago: C581 f%u vb %u crash keyed (damage +%u, vol %u, pitch %u)\n",
            (unsigned)psx_mod_read_word(0x800970D8u), (unsigned)psx_mod_read_word(0x80095250u), (unsigned)impact, (unsigned)out, (unsigned)pitch);
}
static void c581_vblank(void) {
    if (!c581_on()) return;
    uint32_t vb = psx_mod_read_word(0x80095250u), fc = psx_mod_read_word(0x800970D8u);
    uint32_t dmg = psx_mod_read_half(0x8009B220u), mx = psx_mod_read_half(0x80096E7Cu);
    uint32_t v = c581_voice(), ended = c581_ended(v);
    if (s581_prev_end && !ended) {                               /* a key-on on channel 2's voice (Driver 1's crash or ours) */
        s581_last_key_fc = fc;
        if (c581_log()) fprintf(stdout, "driver.chicago: C581 vb %u channel 2 keyed (sample 0x%05X)\n", (unsigned)vb,
                                (unsigned)psx_mod_read_word(C581_CH2 + 0x1Cu));
    }
    s581_prev_end = ended;
    if (fc != s581_fc) {
        if (fc < s581_fc || fc > s581_fc + 8u) { s581_dmg = dmg; s581_last_key_fc = 0; c581_release("new level"); }
        else {
            static int mn = -1;
            if (mn < 0) { const char* e = getenv("CHI_C581_MIN"); mn = e && *e ? atoi(e) : 100; }
            /* C608 (Infrastructure #199 21.11., user probe 56 F20: 'getting into a damaged car plays the crash sound'; CHI_C608=1,
             * runtime, default OFF): car 0's damage jumps from Tanner's 0 to the entered car's damage (C204 copies the car into slot
             * 0), which this rule took for an impact. Driver 2 CollisionSound only runs for a car-car / car-building strike, never
             * for ChangePedPlayerToCar. Here: within 8 game frames of an on-foot <-> in-car change (or a player model change) the
             * damage is re-synced without a key-on. Host-only like C581. */
            {
                static int c608 = -1; static uint32_t s608_key = 0xFFFFFFFFu, s608_fc;
                if (c608 < 0) { const char* e = getenv("CHI_C608"); c608 = e && *e == '1'; }
                if (c608) {
                    uint32_t key = (uint32_t)chi_c204_u2_foot() | (uint32_t)psx_mod_read_byte(0x8009B0A4u + 2u) << 8;
                    if (key != s608_key) {
                        if (s608_key != 0xFFFFFFFFu && c581_log()) fprintf(stdout, "driver.chicago: C608 f%u player change (foot/model %x -> %x): damage %u re-synced\n",
                                                                         (unsigned)fc, (unsigned)s608_key, (unsigned)key, (unsigned)dmg);
                        s608_key = key; s608_fc = fc;
                    }
                    if (fc - s608_fc <= 8u) s581_dmg = dmg;
                }
            }
            if (dmg > s581_dmg && dmg - s581_dmg >= (uint32_t)mn && (!mx || dmg - s581_dmg < mx / 2u)   /* (half the bar at once = set, not a hit) */
                && fc - s581_last_key_fc > 2u && !s581_hold) {
                c581_keyon(v, dmg - s581_dmg);
                s581_last_key_fc = fc; s581_prev_end = 0;
            }
            s581_dmg = dmg;
        }
        s581_fc = fc;
    }
    uint32_t s0 = psx_mod_read_word(SFX_TAB);
    if (!s581_hold && mx && dmg >= mx && v < 24u && !ended && s0 && psx_mod_read_word(C581_CH2 + 0x1Cu) == s0) {
        s581_hold = 1; s581_hold_vb = vb; s581_mask = psx_mod_read_word(C581_CH2);
        psx_mod_write_word(C581_CH2, 0u);
        fprintf(stdout, "driver.chicago: C581 vb %u wrecked: channel 2 (voice %u) held for the crash\n", (unsigned)vb, (unsigned)v);
    }
    if (s581_hold) {
        if (psx_mod_read_word(C581_CH2)) { s581_mask = psx_mod_read_word(C581_CH2); psx_mod_write_word(C581_CH2, 0u); }   /* (reset by the game) */
        /* the wreck's game-over countdown (mission block 0x800C6F04: +0x104 = 0xFF0 'wrecked', +0x110 = 60 .. 0, FUN_8006A934:
         * 0 -> DAT_8009709C = 1 = the pause menu, whose SpuSetMute(1) (FUN_8004DF28) silences everything): held at 1 until the
         * crash has ended, so the pause comes after it (Driver 2 lets the wreck's crash finish before its failure screen) */
        if (psx_mod_read_word(0x800C6F04u + 0x104u) == 0xFF0u && psx_mod_read_word(0x800C6F04u + 0x110u) == 1u)
            psx_mod_write_word(0x800C6F04u + 0x110u, 2u);
        if (c581_ended(c581_voice())) c581_release("crash ended");
        else if (vb - s581_hold_vb > 160u) c581_release("timeout");
    }
}
#include "chicago/c669/c669_crash.c"   /* C669 (#224): Driver 2's collision-sound rule for the crash sample (CHI_C669, default off) */
#include "chicago/c688/c688_crash.c"   /* C688 (#241): a far crash never cuts off an audible one on channel 2 (CHI_C688_CRASH, default off) */
static void sfx_vblank(uint32_t cs) {
    if (!chicago_active()) c664_pitch();                 /* C664 (#224): Driver 1 maps, ALL BUSES: the AI engine pitch range (inert without CHI_C664) */
    if (!chicago_active()) c688_pitch();                 /* C688 (#241): Driver 1 maps, HELL engine pitch (inert without CHI_C688) */
    c692_d1map();                                        /* C692 / C693 (#243): Driver 1 maps, a Driver 2 pack's gears / the demo Buick's idle (inert without CHI_C692 / CHI_C693) */
    c669_vblank();                                       /* C669 (#224): inert without CHI_C669 */
    c688_crash_step();                                   /* C688 (#241): crash channel kept by the audible crash (inert without CHI_C688_CRASH) */
    c137_trace_vblank();
    c143_horn_table();
    c276_d1_horn_vblank();                               /* C276: Driver 1 cities, a car blocked by Tanner honks */
    {   /* C137: the fixed-pitch siren words only while entry 4 holds the D2 siren (any other level: Driver 1's) */
        int d2 = cs == 4u && s_siren_addr && chicago_active() && psx_mod_read_word(SFX_TAB + 16u * 4u) == s_siren_addr;
        siren_words(d2);
        c650_words();                                    /* C650 (#216): police buses = no police radio (CHI_C650, default off) */
    }
    if (cs != 4u || !s_sfx || s_sfx_n < 4u || !chicago_active() || !psx_mod_game_started()) return;
    c581_vblank();                                       /* C581 (#193): Driver 2's collision sound rule + the crash through the wreck */
    /* d2 cities 14 bug (user 01.11.: car sounds instead of the menu's after Chicago -> Miami -> menu): in the frontend the
     * city list's page-2 cursor sets the CITY word to 3, so chicago_active() and game_started are true there (as in C98), and
     * a fresh-looking Driver 1 bank 0 table (left by the D1 ride) made step 1 write the civilian engines / horns / D2 siren
     * into bank 0's SPU area and table that the frontend's own sounds use (+ restart voices 0 / 1 / 4). Only in a level (C84
     * heartbeat, the C98 rule). */
    if (!(s_lvl_seen && s_vbl_n - s_lvl_beat <= LVL_BEAT_MAX)) return;
    {   uint32_t mg; memcpy(&mg, s_sfx, 4);
        if (mg == SFX_V2_MAGIC) { sfx_v2_vblank(); return; } }
    uint8_t* spu = spu_get_ram_ptr();
    if (!spu) return;
    uint32_t a1 = psx_mod_read_word(SFX_TAB + 16u), sz1 = psx_mod_read_word(SFX_TAB + 20u);
    uint32_t a2 = psx_mod_read_word(SFX_TAB + 32u), sz2 = psx_mod_read_word(SFX_TAB + 36u);
    /* a freshly loaded Driver 1 bank 0: sample 1 57744 B, sample 2 15440 B right behind it */
    uint32_t base0 = psx_mod_read_word(0x800BD484u);   /* bank 0's SPU address (SpuMalloc at InitSound) */
    /* only a COMPLETE load: LoadSoundBank copies the table, uploads the data, then adds the base to every entry */
    if (sz1 == 57744u && sz2 == 15440u && a1 == base0 + 0x3710u && a2 == a1 + sz1 && a1 + sz1 + sz2 <= 0x80000u
        && a1 != s_sfx_done_addr) {
        int32_t cnt; memcpy(&cnt, s_sfx, 4);
        /* layout: bank 12's engine at sample 1's address, its idle at sample 2's address (channels 0 / 1 keep playing
         * from their start addresses), banks 4 / 13 behind bank 12's engine inside sample 1's old space */
        static const uint32_t slot_of[6] = { 1u, 2u, 16u, 17u, 18u, 19u };
        uint32_t dp = 4u + 20u * (uint32_t)cnt, at = a1, ok = 1;
        for (int32_t i = 0; i < cnt && i < 6 && ok; i++) {
            int32_t h[5]; memcpy(h, s_sfx + 4u + 20u * (uint32_t)i, 20);
            uint32_t size = (uint32_t)h[2], pad = (size + 15u) & ~15u;
            uint32_t dst = i == 1 ? a2 : at, lim = i == 1 ? a2 + sz2 : a2;
            if (dp + size > s_sfx_n || dst + size > lim) { ok = 0; break; }
            memcpy(spu + dst, s_sfx + dp, size);
            uint32_t e = SFX_TAB + 16u * slot_of[i];
            psx_mod_write_word(e, dst);
            psx_mod_write_word(e + 4u, size);
            psx_mod_write_word(e + 8u, (uint32_t)h[3]);
            psx_mod_write_word(e + 12u, (uint32_t)h[4]);
            dp += pad;
            if (i != 1) at += pad;
        }
        for (uint32_t ch = 0; ch < 16u; ch++) {          /* voices already on samples 1 / 2: the new pitch base */
            uint32_t b = 0x800BD498u + 0x84u * ch, cur = psx_mod_read_word(b + 0x1Cu);
            if (cur == a1 || cur == a2) psx_mod_write_word(b + 0x44u, 16000u);
        }
        s_sfx_done_addr = a1;
        fprintf(stdout, "driver.chicago: C42 Driver 2 car sounds in SPU RAM 0x%05X..0x%05X\n", a1, at);
    }
    if (s_sfx_done_addr != a1) return;
    /* AI engine channels 7 / 8: the model of the car each one follows */
    for (uint32_t ch = 7; ch <= 8; ch++) {
        uint32_t base = 0x800BD498u + 0x84u * ch;
        uint32_t pos = psx_mod_read_word(base + 0x5Cu) | 0x80000000u;   /* 0x800BD4F4 + ch * 0x84: the car's position (KUSEG) */
        if (pos < 0x8009B16Cu || pos >= 0x8009B16Cu + 0x18Cu * 25u || (pos - 0x8009B16Cu) % 0x18Cu) continue;
        uint32_t car = (pos - 0x8009B16Cu) / 0x18Cu;
        if (car == 0u) continue;
        uint32_t model = psx_mod_read_byte(0x80098950u + 0x50u * (car - 1u) + 0x10u);
        uint32_t smp = sfx_sample_for_model(model), e = SFX_TAB + 16u * smp;
        uint32_t want = psx_mod_read_word(e), cur = psx_mod_read_word(base + 0x1Cu);   /* attr addr (0x800BD4B4) */
        if (!want || want == cur) continue;
        uint32_t vmask = psx_mod_read_word(base) & 0xFFFFFFu;    /* SpuVoiceAttr.voice */
        uint32_t v = 0;
        while (v < 24u && !(vmask & (1u << v))) v++;
        if (v >= 24u) continue;
        psx_mod_write_word(base + 0x1Cu, want);
        psx_mod_write_word(base + 0x44u, psx_mod_read_word(e + 12u));   /* 0x800BD4DC: the sample rate (pitch base) */
        spu_write(0x1F801C06u + 16u * v, (want >> 3) & 0xFFFFu);       /* voice start address */
        if (v < 16u) spu_write(0x1F801D88u, 1u << v); else spu_write(0x1F801D8Au, 1u << (v - 16u));   /* key on */
    }
}

