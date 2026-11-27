/* C688 (Infrastructure #241, 27.11., user probe-61 feedback: 'the buses in Havana don't sound right, they sound weird ... with the ALL BUSES
 * cheat and HELL'). Included by driver_chicago.c right after chicago/c664/c664_snd.c.
 * Measured (devtest/infra241 c688_snd: spu_voices + Driver 1's channel table every tick, Havana night, ALL BUSES, probe-61 env):
 * NIGHTMARE: the AI engine voices (channels 7 / 8, the two nearest chasers) play the shared bus engine at ratio p50 0.69 / 0.88 x,
 * p90 1.56 (the usual up-and-down of a chase). HELL: p50 1.52 / 1.51, p90 1.60 = pinned at C664's Driver 2 cap (1.6 x) the whole
 * run. Cause: HELL (C99) doubles / quadruples the chasers' drive value; Driver 1's ControlCarRevs (0x8004C72C) takes their revs from
 * the wheel speed (FUN_8004C610, no top limit past the last gear) or 20000 while the wheels spin, so HELL chasers - flat out at twice
 * the speed or pinned against the player with spinning wheels - sit at revs 26000-42000 (p50 27520 vs NIGHTMARE 10656); above 32767
 * the signed revs wrap negative, FUN_8004CA5C's arg (revs / 4 - (+0x182 >> 7) + 1000) drops <= 0x80 and FUN_8004DACC leaves the
 * pitch frozen. HELL without the buses (C664 inactive): Driver 1's own rule, ratio p90 2.0-2.2, max 2.5 (worse).
 * Fix CHI_C688=1 (runtime, default OFF; every map, only while the HELL word 0x8009342C is on): the pitch of a revs-pitched AI engine
 * voice (channels 7 / 8, arg != Driver 1's fixed traffic 0x830, followed car with the pursuit flag) is taken from the car's revs read
 * UNSIGNED and divided by HELL's own drive factor (x 4 for +0x12E == 1 chasers, x 2 otherwise = the revs the car would have at the
 * speed it drives without HELL; halving alone left Miami's chasers, revs ~56000, at the cap), then C664's Driver 2 map + cap when
 * C664 is active, else Driver 1's rule. Through the channel's rate word (FUN_8004DACC re-applies it every frame) + the voice's pitch
 * register at once (also while Driver 1 leaves a wrapped frame's pitch alone). Restored to the sample's own rate when HELL goes off.
 * Driver 2 has no HELL (REDRIVER2 gamesnd.c: AI engine pitch = revs / 4 + 1500, revs from GetEngineRevs / 20160 on wheelspin): the
 * halving is our rule for a cheat beyond Driver 2. Test aid: none (c688_snd reads the channel table). M8: host-only now (PS1 path:
 * ~8 words in FUN_8004CA5C's pursuit-engine arg: lhu + srl 2 / 1 under the HELL word). */
static int c688_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C688"); v = e && *e == '1'; } return v; }
/* the arg FUN_8004CA5C would give channel ch from the followed car's revs, unsigned / HELL's factor; 0 = not a HELL pursuit-engine voice */
static int32_t c688_arg(uint32_t ch) {
    if (!c688_on() || !psx_mod_read_word(0x8009342Cu) || !psx_mod_game_started() || (ch != 7u && ch != 8u)) return 0;
    uint32_t b = 0x800BD498u + 0x84u * ch;
    int32_t arg = (int16_t)psx_mod_read_half(b + 0x50u);
    if (arg <= 0x80 || arg == 0x830) return 0;           /* traffic (fixed 0.51 x) / nothing keyed */
    uint32_t pos = psx_mod_read_word(b + 0x5Cu) | 0x80000000u;
    if (pos < 0x8009B16Cu || pos >= 0x8009B16Cu + 0x18Cu * 25u || (pos - 0x8009B16Cu) % 0x18Cu) return 0;
    uint32_t car = pos - 0xC8u;                          /* +0x5C = the car's position (car + 0xC8) */
    uint32_t purs = psx_mod_read_byte(car + 0x12Eu) == 1u;
    if (!purs && psx_mod_read_byte(car + 3u) != 1u) return 0;
    /* HELL's own factor (exe_patches C99 SPD cave): drive value x 2, x 4 where Driver 1 halved it (car +0x12E == 1) */
    uint32_t revs = psx_mod_read_half(car + 0x180u) >> (purs ? 2u : 1u);
    int32_t rv2 = (int16_t)psx_mod_read_half(car + 0x182u);
    int32_t a = (int32_t)(revs >> 2) - (rv2 >> 7) + 1000;
    return a < 0x100 ? 0x100 : a;
}
/* Driver 1's rule with the HELL arg on the channels C664 does not handle (C664 off / no bus in / Driver 1 map without ALL BUSES) */
static uint8_t s_c688_mod[2];
static void c688_pitch(void) {
    if (!c688_on()) return;
    int d1 = !chicago_active();
    int c664_did = d1 ? (c664_on() && s_c637 == 1 && psx_mod_game_started()) : s_c664 != 0;   /* C664's (b) took the HELL arg itself */
    for (uint32_t ch = 7; ch <= 8u; ch++) {
        uint32_t b = 0x800BD498u + 0x84u * ch, smp = psx_mod_read_word(b + 0x1Cu), base = 0;
        for (uint32_t k = d1 ? 1u : 16u; k <= (d1 ? 2u : 23u) && !base; k++)
            if (smp && psx_mod_read_word(SFX_TAB + 16u * k) == smp) base = psx_mod_read_word(SFX_TAB + 16u * k + 12u);
        int32_t ha = c664_did ? 0 : c688_arg(ch);
        if (!ha) {                                       /* not ours (any more): the sample's own rate back once */
            if (s_c688_mod[ch - 7u] && !c664_did && base && psx_mod_read_word(b + 0x44u) != base) psx_mod_write_word(b + 0x44u, base);
            s_c688_mod[ch - 7u] = 0;
            continue;
        }
        if (!base) continue;
        int32_t arg = (int16_t)psx_mod_read_half(b + 0x50u);
        uint32_t rate = (uint32_t)((uint64_t)base * (uint32_t)ha / (uint32_t)arg);
        if (psx_mod_read_word(b + 0x44u) != rate) psx_mod_write_word(b + 0x44u, rate);
        s_c688_mod[ch - 7u] = 1;
        uint32_t vmask = psx_mod_read_word(b) & 0xFFFFFFu, v = 0;
        while (v < 24u && !(vmask & (1u << v))) v++;
        uint32_t sc = psx_mod_read_half(b + 0x52u);
        if (v < 24u && sc) {
            uint32_t pm = (sc * (uint32_t)arg) >> 12, pitch = (uint32_t)((uint64_t)rate * pm / 44100u);
            if (pitch > 0x3FFFu) pitch = 0x3FFFu;
            if (psx_mod_read_half(b + 0x14u) != pitch) {
                spu_write(0x1F801C04u + 16u * v, pitch);
                psx_mod_write_half(b + 0x14u, (uint16_t)pitch);
            }
        }
    }
}
