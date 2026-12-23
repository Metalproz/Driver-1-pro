/* driver_chicago_08_map_camera_sky.c: part 8 of 15 of driver_chicago.c (C897).
 * #included by driver_chicago.c in this order, not compiled alone; it uses the statics of the parts before it.
 * Holds:
 *   - traffic light glows (C185), day words of CITY 3, minimap and map screen (C12, C483, C494, C510, C511, C565)
 *   - chase camera (C163, C478, C509), turning (C165), car boxes (C150)
 *   - sky, music per weather, rain / snow / night look (C10, C132, C174, C301, C689), neon colour cycles (C147)
 ==== C897 end of the part header ==== */
/* Traffic light glows (2026-10-13): LA's city code (CITY 3, shared with Chicago) draws them at
 * offsets for LA's light models, as immediates in the exe (0x800530E4.., 0x80053764 helper).
 * While Chicago is loaded these words hold Chicago's offsets (model coordinates of the D2
 * signal heads after the converter's quarter turn: TLIGHT01 head at x 0, TLIGHT02 = TLIGHT00
 * at x 565, rows y -957 / -876 / -795, front z -100; one street lamp at x 560, y -1640), and
 * LA's own otherwise. Written only over one of the two known values. */
/* M3 Havana (hav4: D2 TLIGHT1 -> TLIGHT00, SLIGHT1 -> SLIGHT01): its signal head is HORIZONTAL (lenses at x 446 / 550 /
 * 654, y -1094..-1051, front z +71); Driver 1's code places red / amber / green by y only, so all three glows sit on
 * the middle lens (x 550, y -1072); street lamp head x 359, y -1790 (Polish: SLIGHT01 head x 403, y -1820, with
 * Chicago's offset between Polish's head and the plugin's glow point: -44 / +30). */
static const uint32_t s_glow_words[][6] = {          /* address, LA, Chicago, Havana, Las Vegas, Rio */
    { 0x800530E4u, 0x2406FCFEu, 0x24060505u, 0x240604F6u , 0x24060579u, 0x24060683u },   /* kind 0 (TLIGHT00) a2: x = a2 - 720 */
    { 0x800530F8u, 0x2406FD26u, 0x240602D0u, 0x240602D0u , 0x24064306u, 0x240602D0u },   /* kind 1 (TLIGHT01) a2; Vegas (vegas4
                                     pole light, lens x 54): 774 + 0x4000 = C133's own-height mark (exe cave LGTY) */
    { 0x800537E4u, 0x2406FA4Cu, 0x2406FC43u, 0x2406FBD0u , 0x2406FAA8u, 0x2406FB4Bu },   /* red y */
    { 0x800537F8u, 0x2406FABAu, 0x2406FC94u, 0x2406FBD0u , 0x2406FB19u, 0x2406FBB3u },   /* amber y */
    { 0x8005380Cu, 0x2406FB28u, 0x2406FCE5u, 0x2406FBD0u , 0x2406FB8Au, 0x2406FC1Au },   /* green y */
    { 0x80053814u, 0x2407FFBAu, 0x2407FF9Cu, 0x24070047u , 0x24070046u, 0x2407000Du },   /* z (front face) */
    { 0x80053118u, 0x2405044Cu, 0x24050230u, 0x24050167u , 0x24050450u, 0x24050254u },   /* kind 3 SLIGHT01 lamp 1 x */
    { 0x8005311Cu, 0x2406F79Au, 0x2406F998u, 0x2406F902u , 0x2406F447u, 0x2406F880u },   /* kind 3 lamp 1 y */
    { 0x80053130u, 0x2405FBB4u, 0x24050230u, 0x24050167u , 0x2405FBB0u, 0x24050254u },   /* kind 3 lamp 2 x (Chicago / Havana / Rio: the same lamp) */
    { 0x80053138u, 0x2406F79Au, 0x2406F998u, 0x2406F902u , 0x2406F447u, 0x2406F880u },   /* kind 3 lamp 2 y */
    { 0x8005310Cu, 0x2405FC7Cu, 0x2405FC7Cu, 0x2405FC7Cu , 0x24050444u, 0x2405FC7Cu },   /* kind 2 SLIGHT00 lamp x (one glow) */
    { 0x80053114u, 0x2406F6D2u, 0x2406F6D2u, 0x2406F6D2u , 0x2406F5F8u, 0x2406F6D2u },   /* kind 2 lamp y */
    /* C185 (Infrastructure #12): Las Vegas' pole light (D2 TLIGHT02 -> kind 1) is turned 48 by the converter (Chicago's pole
     * rule) although it already faces -z, so its object yang is a quarter off and the helper's yang rule (0x80053764: a0 =
     * obj[0xd] << 6 within +-9 of 0 / 2048 -> NS) showed the other axis on all 208 straight poles. Kind 1's branch now enters
     * one word earlier, at the kind-0 path's dead delay slot (followed only by the epilogue), which holds xori a0, a0, 0x400
     * in Las Vegas: 0 <-> 1024, 2048 <-> 3072 (a0 is 0..4032, no wrap); offline 212 / 212 poles agree. CHI_C185=0: off. */
    { 0x800530A8u, 0x10A30011u, 0x10A30011u, 0x10A30011u , 0x10A30010u, 0x10A30011u },   /* beq a1, v1 -> 0x800530F0 / EC */
    { 0x800530ECu, 0x00000000u, 0x00000000u, 0x00000000u , 0x38840400u, 0x00000000u },   /* nop / xori a0, a0, 0x400 */
};
static int c185_on(void) {
    static int en = -1;
    if (en < 0) { const char* e = getenv("CHI_C185"); en = !(e && *e == '0'); }
    return en;
}
/* glow words: column 1 LA, 2 Chicago, 3 Havana, 4 Las Vegas, 5 Rio (written only over one of the known values).
 * Las Vegas (vegas1, Polish 28.10.): vertical heads (3 identical on the arm; Driver 1 draws one glow set: the head nearest
 * the pole, x 681), lenses in thirds y -1368 / -1255 / -1142 (texture not split per lens: assumed), front z 70; SLIGHT00
 * = D2 DLIGHT01, double-headed like LA's lamp: heads (+-1148, -3031) -> glow (+-1104, -3001) (Chicago's -44 / +30 offset,
 * mirrored); vegas2 (Polish 28.10.) names it SLIGHT01 = kind 3 (0x80053118.., two glows: +-1104, -3001) and the single lamp
 * (1136, -2598) SLIGHT00 = kind 2 (0x8005310C / 14, one glow) -> (1092, -2568). (vegas1 had the names the other way.) Rio (rio1): one head x 947, red -1205 / amber -1101 / green -998 (separate lens textures), front z 13; lamp
 * SLIGHT01 only (as Chicago / Havana: both lamp words) head (640, -1950) -> (596, -1920). Neither city has a TLIGHT01. */
/* C133: kind 1's own lens height / depth against kind 0's (exe cave LGTY, words LGDY / LGDZ): Las Vegas' pole light
 * (vegas4, Polish: lenses (54, -709 / -615 / -521, -5)) vs the arm head (-1368 / -1255 / -1142, z 70): +659, -75 (amber /
 * green land 19 / 38 below their lens: one shared offset). 0 elsewhere. */
static void switch_glow_kind1(int col) {
    int32_t dy = col == 4 ? 659 : 0, dz = col == 4 ? -75 : 0;
    if ((int32_t)psx_mod_read_word(0x80093638u) != dy) psx_mod_write_word(0x80093638u, (uint32_t)dy);
    if ((int32_t)psx_mod_read_word(0x8009363Cu) != dz) psx_mod_write_word(0x8009363Cu, (uint32_t)dz);
}
static void switch_glow(int col) {
    switch_glow_kind1(col);
    for (unsigned i = 0; i < sizeof s_glow_words / sizeof s_glow_words[0]; i++) {
        uint32_t cur = psx_mod_read_word(s_glow_words[i][0]), want = s_glow_words[i][col];
        if ((s_glow_words[i][0] == 0x800530A8u || s_glow_words[i][0] == 0x800530ECu) && !c185_on())
            want = s_glow_words[i][1];                     /* C185 off: Driver 1's words */
        int known = 0;
        for (int c = 1; c < 6; c++) known |= cur == s_glow_words[i][c];
        if (cur != want && known)
            psx_mod_write_code_word(s_glow_words[i][0], want);   /* code immediates: executable-RAM path */
    }
}
/* Chicago by DAY (user R15, 2026-10-13): LA is night-only, and the exe gives CITY 3 its night
 * look in these places; while Chicago day is loaded they compare CITY with no city (0x7F)
 * instead, so Chicago behaves like the day cities (Miami's colours). Chicago by night keeps
 * LA's night behaviour on D2's night textures. */
static const uint32_t s_day_words[][3] = {           /* address, LA, Chicago day */
    { 0x800298D8u, 0x24020003u, 0x2402007Fu },   /* fog / sky colour pair: LA's dark one */
    { 0x8003A6B4u, 0x24020003u, 0x2402007Fu },   /* ambient 0x282828 */
    { 0x8003B19Cu, 0x24100003u, 0x2410007Fu },   /* 0x80079AF0 calls skipped in LA */
    { 0x8003C974u, 0x24020003u, 0x2402007Fu },   /* 0x800970C0 -> 0x800970AC */
    { 0x80047030u, 0x24020003u, 0x2402007Fu },   /* sun / lens flare skipped in LA */
    { 0x8004B248u, 0x24020003u, 0x2402007Fu },   /* headlights always on */
    { 0x800437E0u, 0x24020003u, 0x2402007Fu },   /* big light halo (night or CITY 3) */
    { 0x80023640u, 0x24020003u, 0x2402007Fu },   /* car lights on (gp+0xD0 for CITY 3 and 5; 0x80025874 -> 0x80046000) */
    /* C39 (13.10.): level init 0x8002360C compares CITY with s1 = 3 (set at 0x80023720) */
    { 0x8002379Cu, 0x14510003u, 0x10000003u },   /* bne v0,s1 -> b: no 0x800430B8 light halo / trail setup */
    { 0x80023CD8u, 0x14510002u, 0x10000002u },   /* bne v0,s1 -> b: lights flag 0x800970E8 stays 0 (player lamps 0x8003B064) */
};
static void switch_words(const uint32_t (*t)[3], unsigned n, int alt) {
    for (unsigned i = 0; i < n; i++) {
        uint32_t cur = psx_mod_read_word(t[i][0]);
        uint32_t want = t[i][alt ? 2 : 1];
        if (cur != want && (cur == t[i][1] || cur == t[i][2]))
            psx_mod_write_code_word(t[i][0], want);              /* code: executable-RAM path */
    }
}
/* ---- #172 (Infrastructure #172, 18.11., user probe 54): minimap / map screen rows (all default OFF) ------------------------------
 * C510 (CHI_C510=1): out-of-range minimap tiles plain red like Driver 1's. LoadMapTile 0x80056278 fills a tile outside the map with
 *   the frame byte +0x11 (CITY 3: word 4 bits 8..15). Driver 1's frames carry 0 = CLUT index 0 = its road red (LA (216, 40, 80)).
 *   Ours carried Driver 2's dummy & 15 (polish_map: Vegas 0x0B, Chicago 0x09 ...) = one 4-bit pixel of that colour + one of
 *   index 0 = alternating columns = the grey lines (snap 42; D2 overmap.c LoadMapTile fills the full byte 0xBB / 0x99 ...).
 *   Fill = the city CLUT's reddest entry in both nibbles (Chicago 4, Havana 0, Vegas 3, Rio 3 = the road red), read from the
 *   loaded lump (0x800975F8 + 0x148 + MAP_CLUT_EXTRA). Beyond D2 (user rule: Driver 1's look). PS1: frame data word.
 * C494 (CHI_C494=1 + exe CHI_C494_EXE): minimap zoom word MZ 0x80093610 = 307 (x 1.2, Q8) in a Driver 2 city, 0 elsewhere (Driver 1
 *   exactly); CITY 3's compass vector 0x8008B248 (LA (6, 19)) shortened to (5, 16) meanwhile so the N keeps its size.
 * C483 (CHI_C483=1 + exe CHI_C483_EXE): the map screen's layout words for MAPC's Driver 2 branch, written every vblank in a Driver 2
 *   city (C153's fit layout when CHI_C483 is off, so a C483 exe alone still shows probe 54's map). Driver 2's DrawFullscreenMap
 *   (overmap.c): 1:1 map pixels on its 320-wide screen, centred on the player, clamped to the map, d-pad pans 8 map pixels per
 *   map frame -> on Driver 1's 512-wide screen 51 x 32 screen pixels per 32-pixel tile (x 1.6 = 512 / 320, y 1:1), pan 13 / 8
 *   screen pixels per drawn map frame (CHI_C483_SX / CHI_C483_SY / CHI_C483_PX / CHI_C483_PY tunables). Driver 1's art kept: its
 *   paper GT4 + semi-transparent tile FT4s, marker, text. Host-only (M8: the same arithmetic in MAPC, ~90 words).
 * C511 (exe CHI_C511_EXE: no world under the open map, off-screen map tiles not decoded, exe_patches c511_patches; runtime CHI_C511=1:
 *   the decoded-tile cache below). */
#define C172_MZ   0x80093610u
#define C172_MK   0x80093614u
#define C172_MFP  0x8009362Cu
#define C172_ML50 0x80093630u
#define C172_MST  0x80093634u
#define C172_N3   (0x8008B230u + 3u * 8u)
static int c172_env(const char* n, int def) { const char* e = getenv(n); return e && *e ? atoi(e) : def; }
static int c510_on(void) { static int v = -1; if (v < 0) v = c172_env("CHI_C510", 0) == 1; return v; }
static int c494_on(void) { static int v = -1; if (v < 0) v = c172_env("CHI_C494", 0) == 1; return v; }
static int c483_on(void) { static int v = -1; if (v < 0) v = c172_env("CHI_C483", 0) == 1; return v; }
/* C510: the fill byte for the D2 city's loaded lump (0 = not known yet) */
static uint32_t c510_fill(void) {
    static uint32_t s_base, s_clutw, s_fill;
    uint32_t base = psx_mod_read_word(0x800975F8u) | 0x80000000u;   /* (Driver 1 keeps it as a KUSEG pointer) */
    if (base < 0x80010000u || base >= 0x80200000u) return 0u;
    uint32_t ca = base + 0x148u + psx_mod_read_word(0x800978A4u);
    uint32_t cw = psx_mod_read_word(ca) ^ psx_mod_read_word(ca + 4u) ^ psx_mod_read_word(ca + 28u);
    if (base == s_base && cw == s_clutw && s_fill) return s_fill;
    int best = -100000, bi = 0;
    for (int i = 0; i < 16; i++) {
        uint32_t c = psx_mod_read_half(ca + 2u * (uint32_t)i);
        int r = (int)(c & 31u) << 3, g = (int)(c >> 5 & 31u) << 3, b = (int)(c >> 10 & 31u) << 3;
        int red = r - (g + b) / 2;
        if (red > best) { best = red; bi = i; }
    }
    s_base = base; s_clutw = cw; s_fill = (uint32_t)bi * 0x11u;
    return s_fill;
}
/* C511 (CHI_C511=1 + exe CHI_C511_EXE): LoadMapTile's decoded-tile cache (exe DCAC copies CACHE + idx x 512 instead of the RNC2
 * decode) while the map screen is open in a Driver 2 city: every tile of the loaded lump decoded once (RNC method 2 =
 * d2overlay.rnc2 / Driver 1 FUN_80026140, src = lump + offset + the 18-byte header) into host memory (M8: PS1 decodes as before). */
#define C172_CACHE 0x80093618u
static int c511_on(void) { static int v = -1; if (v < 0) v = c172_env("CHI_C511", 0) == 1; return v; }
struct c511_rnc { uint32_t p, end; uint32_t bits; };
static int c511_byte(struct c511_rnc* r) { return r->p < r->end ? psx_mod_read_byte(r->p++) : (r->p++, 0); }
static int c511_get(struct c511_rnc* r, int n) {
    int v = 0;
    while (n--) {
        int nb = (r->bits & 0x80u) ? 1 : 0;
        r->bits = (r->bits << 1) & 0xFFu;
        if (!r->bits) { r->bits = (uint32_t)c511_byte(r); nb = (r->bits & 0x80u) ? 1 : 0; r->bits = ((r->bits << 1) & 0xFFu) | 1u; }
        v = (v << 1) + nb;
    }
    return v;
}
static int c511_off(struct c511_rnc* r) {
    int v = 0;
    if (c511_get(r, 1)) {
        v = c511_get(r, 1);
        if (c511_get(r, 1)) { v = v * 2 + 4 + c511_get(r, 1); if (!c511_get(r, 1)) v = v * 2 + c511_get(r, 1); }
        else if (v == 0) v = c511_get(r, 1) + 2;
    }
    return (v << 8) + c511_byte(r) + 1;
}
static int c511_unpack(uint32_t src, uint32_t limit, uint8_t* out, int size) {
    struct c511_rnc r = { src, limit, 0 };
    int n = 0;
    c511_get(&r, 2);
    while (n < size && r.p < r.end) {
        int len, off;
        if (!c511_get(&r, 1)) { out[n++] = (uint8_t)c511_byte(&r); continue; }
        len = 2;
        if (!c511_get(&r, 1)) {
            len = 4 + c511_get(&r, 1);
            if (c511_get(&r, 1)) {
                len = (len - 1) * 2 + c511_get(&r, 1);
                if (len == 9) { len = (c511_get(&r, 4) + 3) * 4; while (len-- && n < size) out[n++] = (uint8_t)c511_byte(&r); continue; }
            }
            off = c511_off(&r);
        } else if (c511_get(&r, 1)) {
            if (c511_get(&r, 1)) { len = c511_byte(&r) + 8; if (len == 8) { if (!c511_get(&r, 1)) break; continue; } }
            else len = 3;
            off = c511_off(&r);
        } else off = c511_byte(&r) + 1;
        while (len-- && n < size) { out[n] = off <= n ? out[n - off] : 0; n++; }
    }
    return n;
}
#include "chicago/c565/c565_mapscroll.c"   /* C565 (#190): pause-map scroll while panning (CHI_C565_SCROLL, default off) */
static uint32_t c511_cache(int want) {
    static uint32_t s_buf, s_base, s_sig, s_ok;
    if (!want) return 0u;
    static int s_why;
    if (psx_mod_read_word(0x80056384u) != (0x08000000u | (0x8008A568u >> 2 & 0x3FFFFFFu))) {   /* exe without DCAC */
        if (!(s_why & 1)) { s_why |= 1; fprintf(stdout, "driver.chicago: C511 cache off: no DCAC (%08X)\n", (unsigned)psx_mod_read_word(0x80056384u)); }
        return 0u;
    }
    uint32_t base = psx_mod_read_word(0x800975F8u) | 0x80000000u, n = psx_mod_read_byte(0x8008B0C8u + 0x10u);   /* (a KUSEG pointer) */
    if (base < 0x80010000u || base >= 0x80200000u || n == 0u) {
        if (!(s_why & 2)) { s_why |= 2; fprintf(stdout, "driver.chicago: C511 cache off: lump %08X tiles %u\n", (unsigned)base, (unsigned)n); }
        return 0u;
    }
    uint32_t sig = 0x811C9DC5u;
    for (uint32_t i = 0; i < n * 2u; i += 4u) sig = (sig ^ psx_mod_read_word(base + i)) * 16777619u;
    if (s_ok && base == s_base && sig == s_sig) return s_buf;
    if (!s_buf) {                                       /* C565 (#190): a 0x100-byte plan header in front of the cache */
        uint32_t hdr = c565s_on() ? 0x100u : 0u, a = psx_mod_alloc_guest_memory(hdr + 256u * 512u, 16u);
        s_buf = a ? a + hdr : 0u;
    }
    if (!s_buf) return 0u;
    uint8_t tile[512];
    for (uint32_t k = 0; k < n; k++) {
        uint32_t o = psx_mod_read_half(base + 2u * k);
        memset(tile, 0, sizeof tile);
        c511_unpack(base + o + 18u, base + 0x10000u, tile, 512);
        for (uint32_t j = 0; j < 512u; j += 4u)
            psx_mod_write_word(s_buf + 512u * k + j, (uint32_t)tile[j] | (uint32_t)tile[j + 1] << 8 | (uint32_t)tile[j + 2] << 16 | (uint32_t)tile[j + 3] << 24);
    }
    s_base = base; s_sig = sig; s_ok = 1;
    fprintf(stdout, "driver.chicago: C511 map tile cache: %u tiles of lump %08X decoded\n", (unsigned)n, (unsigned)base);
    return s_buf;
}
/* C483 / C494 / C511: every vblank after MAPD2 (d2 = a Driver 2 city with its own map frame) */
static void c612_map_beat(int open);                     /* C612 (#198, chicago/u2/u2_c609.c): the map screen keeps the level's heartbeat */
static void c172_map_vblank(int d2) {
    /* C494 */
    uint32_t mz = (d2 && c494_on()) ? 307u : 0u;
    if (psx_mod_read_word(C172_MZ) != mz) psx_mod_write_word(C172_MZ, mz);
    {
        uint32_t nx = psx_mod_read_word(C172_N3), ny = psx_mod_read_word(C172_N3 + 4u);
        if (mz && nx == 6u && ny == 19u) { psx_mod_write_word(C172_N3, 5u); psx_mod_write_word(C172_N3 + 4u, 16u); }
        else if (!mz && nx == 5u && ny == 16u) { psx_mod_write_word(C172_N3, 6u); psx_mod_write_word(C172_N3 + 4u, 19u); }
    }
    /* C483 layout */
    static int32_t panx, pany; static uint32_t lastbuf;
    int open = psx_mod_read_word(0x800967E8u) != 0u;
    c612_map_beat(open && d2);                           /* C612 (#198, CHI_C612) */
    uint32_t buf = psx_mod_read_word(0x80097534u) & 1u;
    int toggled = buf != lastbuf;
    if (!open || !d2) { panx = pany = 0; }
    else if (toggled) {                                  /* a map frame was drawn: pan by the held d-pad, count frames */
        uint32_t pad = psx_mod_read_word(0x8009752Cu) & 0xFFFFu;
        int px = c172_env("CHI_C483_PX", 13), py = c172_env("CHI_C483_PY", 8);
        if (c565s_on() && c565s_mod4() && px == 13) {         /* C565 (#190): steps of 4 px for the scroll (12 x 4, 16: 12.8 average) */
            static unsigned s_c565_px; px = (s_c565_px++ % 5u) == 4u ? 16 : 12;
        }
        if (c483_on()) {
            if (chi_c642_flipx() && (pad & 0xA000u) && (pad & 0xA000u) != 0xA000u) pad ^= 0xA000u;   /* #215 C642: the mirrored map pans the way the d-pad points */
            if (pad & 0x8000u) panx -= px; else if (pad & 0x2000u) panx += px;
            if (pad & 0x1000u) pany -= py; else if (pad & 0x4000u) pany += py;
        }
    }
    lastbuf = buf;
    c565_install();                                      /* C565 (#190): the scroll words while CITY 3 runs */
    uint32_t c511c;
    {   /* C511: the decoded-tile cache only while the map screen is open (the level's own init / ring loads decode as before) */
        uint32_t c = c511_cache(c511_on() && open && d2);
        if (psx_mod_read_word(C172_CACHE) != c) psx_mod_write_word(C172_CACHE, c);
        c511c = c;
    }
    if (!d2 || !c511c) c565_plan(0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0u);
    if (!d2) return;
    int32_t u = (int32_t)psx_mod_read_word(0x80096D24u) + 48, q = (int32_t)psx_mod_read_word(0x80096D28u) + 48;
    int32_t w = (int32_t)psx_mod_read_word(0x8008B0C8u + 8u), h = (int32_t)psx_mod_read_word(0x8008B0C8u + 12u);
    int32_t m = h >> 5, n = w >> 5;
    if (m <= 0 || n <= 0) return;
    int32_t sx, sy, fp, l50;
    if (c483_on()) {
        sx = c172_env("CHI_C483_SX", 51); sy = c172_env("CHI_C483_SY", 32);
        int32_t qx = q * sx / 32, wx = m * sx;
        fp = 256 - qx - panx;
        if (wx > 512) { if (fp > 0) fp = 0; if (fp < 512 - wx) fp = 512 - wx; } else fp = (512 - wx) / 2;
        panx = 256 - qx - fp;
        int32_t uy = u * sy / 32, l0 = w + sy - uy - 120;
        l50 = l0 + pany;
        if (n * sy > 240) { int32_t lo = w - (n - 1) * sy, hi = w + sy - 240; if (l50 < lo) l50 = lo; if (l50 > hi) l50 = hi; }
        else l50 = w - (n - 1) * sy - (240 - n * sy) / 2;
        pany = l50 - l0;
    } else {                                                    /* C153's fit (exe_patches C153 block, same arithmetic) */
        int32_t s = 512 / m, s2 = 240 / n;
        if (s2 < s) s = s2;
        if (s > 32) s = 32;
        sx = sy = s;
        fp = (512 - m * s) / 2;
        l50 = w - n * s + s - (240 - n * s) / 2;
    }
    int32_t X = fp + q * sx / 32, Y = w - l50 + sy - u * sy / 32;
    uint32_t mk = (uint32_t)(uint16_t)(X - l50) | (uint32_t)(uint16_t)(Y - fp) << 16, st = (uint32_t)sx | (uint32_t)sy << 16;
    {   /* C511 (exe MDRW): MST bit 15 = the layout has not changed for 3 drawn map frames (both draw buffers hold this map; with
         * the world not drawn under the open map nothing else touches them) -> the pause loop draws nothing at all */
        static uint32_t s_lay; static int s_same;
        uint32_t lay = (uint32_t)fp * 2654435761u ^ (uint32_t)l50 * 40503u ^ mk ^ st * 7u ^ psx_mod_read_word(0x800BE9B4u) ^ psx_mod_read_word(0x800975ECu);
        if (!open) s_same = 0;
        else if (lay != s_lay) { s_lay = lay; s_same = 0; }
        else if (toggled && s_same < 100) s_same++;
        if (c511_on() && open && s_same >= 3) st |= 0x8000u;
    }
    if (psx_mod_read_word(C172_MFP) != (uint32_t)fp) psx_mod_write_word(C172_MFP, (uint32_t)fp);
    if (psx_mod_read_word(C172_ML50) != (uint32_t)l50) psx_mod_write_word(C172_ML50, (uint32_t)l50);
    if (psx_mod_read_word(C172_MK) != mk) psx_mod_write_word(C172_MK, mk);
    if (psx_mod_read_word(C172_MST) != st) psx_mod_write_word(C172_MST, st);
    c565_plan(open, d2, fp, l50, sx, sy, w, h, X, Y, c511c);   /* C565 (#190): the next map frame's scroll plans (both buffers) */
    {   /* C483 part 2 (exe TGTC): the mission target marker 0x800BE9B4 / BC in the same transform (Driver 1's FUN_80058278 used
         * LA's constants for CITY 3): map col / row = the player's (calibrated) + the world offset / scale */
        uint32_t pc = 0x8009B0A4u + 0x18Cu * (psx_mod_read_word(0x80096888u) & 0xFFu);
        int32_t scale = (int32_t)psx_mod_read_word(0x8008B0C8u + 0x14u);
        if (scale > 0) {
            int32_t xp = (int32_t)psx_mod_read_word(pc + 0xC8u), zp = (int32_t)psx_mod_read_word(pc + 0xD0u);
            int32_t xt = (int32_t)psx_mod_read_word(0x800BE9B4u), zt = (int32_t)psx_mod_read_word(0x800BE9BCu);
            int32_t ut = u + zt / scale - zp / scale, qt = q + xt / scale - xp / scale;
            int32_t Xt = fp + qt * sx / 32, Yt = w - l50 + sy - ut * sy / 32;
            uint32_t mkt = (uint32_t)(uint16_t)(Xt - l50) | (uint32_t)(uint16_t)(Yt - fp) << 16;
            if (psx_mod_read_word(0x8009361Cu) != mkt) psx_mod_write_word(0x8009361Cu, mkt);
        }
    }
}
/* Minimap (C12, Polish): the exe's per-city frame table 0x8008B080 (24 bytes per CITY: x / y
 * offset, width, height, toptile | fill << 8, units per pixel) gets Driver 2's map frame in the
 * CITY 3 entry while Chicago is chosen (the level init 0x800541E8 reads it), LA's otherwise. */
#define MAP_ENTRY3          (0x8008B080u + 3u * 24u)
#define MAP_CAL             0x80093760u     /* C154: MSZ, MBZ, MSX, MBX (zero block) */
static void minimap_vblank(int chi) {
    /* LA's own entry, as in the exe (C62 16.10.: it used to be copied from RAM on the first vblank,
     * which during boot ran before the exe was loaded and saved garbage: LA's minimap all red) */
    static const uint32_t la[6] = { 324u, 175u, 192u, 416u, 78u, 2812u };
    if (!s_have_map) return;
    uint32_t cur[6];
    for (int i = 0; i < 6; i++) cur[i] = psx_mod_read_word(MAP_ENTRY3 + 4u * (uint32_t)i);
    if (!chi && cur[2] == 0) return;                      /* exe data not loaded yet */
    const uint32_t* want = chi ? s_chi_map : la;
    uint32_t w510[6];                                     /* C510 (#172): out-of-range tiles in the city's road red */
    if (chi && c510_on() && d2_city() >= 0) {
        uint32_t f = c510_fill();
        if (f) { memcpy(w510, want, sizeof w510); w510[4] = (w510[4] & ~0xFF00u) | f << 8; want = w510; }
    }
    if (memcmp(cur, want, sizeof cur))
        for (int i = 0; i < 6; i++) psx_mod_write_word(MAP_ENTRY3 + 4u * (uint32_t)i, want[i]);
    /* C154 (exe c154_patches): the D2 city's per-axis minimap calibration, written with the frame (same vblank, so the level
     * init 0x800541C8 sees both); zeros = Driver 1's col / row formula (LA, Driver 1 cities, packages without mapcal.bin) */
    for (int i = 0; i < 4; i++) {
        uint32_t c = chi ? s_map_cal[i] : 0u;
        if (psx_mod_read_word(MAP_CAL + 4u * (uint32_t)i) != c) psx_mod_write_word(MAP_CAL + 4u * (uint32_t)i, c);
    }
}
/* C150 (exe c150_patches, CBOX): CBXT 0x80093770 = 6 x {half x, half z, centre z, 0} int16: entry 0 = the player's body
 * offset (its box stays PBX / PBZ), 1-4 = models 1-4 (cop, civilians) from the city's car_cbx rows (kind 0 = AI slot + 1,
 * kind 1 = player choice); zeros = Driver 1's boxes (LA, Driver 1 cities, packages without the rows). */
#define CBXT 0x80093770u
/* C163 (Infrastructure #5 31.10.): Driver 1's chase camera FUN_8003CFE8 = Driver 2's retail PlaceCameraFollowCar with the level
 * init's constants: height 0x8008A1E0 = -300 (above the physics origin = the pivot), max distance 0x80096A64 = 1600 (current
 * 0x80096A60), pitch 25 degrees; in-car eye 0x80096A84 (500). Written in a Driver 2 city whenever the words hold Driver 1's init
 * values or the last values written here (replay director / end-of-chase zoom untouched); 500 back elsewhere.
 * v2 (user 31.10., 'd2 cities 12': "take Miami's camera height as the reference ... cars take too much space on the screen"):
 * a regular-size car gets EXACTLY Driver 1's words (-300 / 1600); big / small cars scale BOTH by Driver 2's per-car distance
 * ratio vs a regular reference car, (2 box.z + box.y + 327) / (2 ref.z + ref.y + 327) (REDRIVER2 camera.c max distance
 * colBox.vz x 2 + colBox.vy + 248 in Driver 1 units; ref = the median civilian colBox (84, 375) x 1.32 = (111, 495)): similar
 * triangles around the pivot, so the fixed pitch frames every car like Driver 1's (a height scaled alone put the bus below
 * the picture). Rio bus x1.91 (3054 / -572), Mini x0.68 (1085 / -202); ratios 0.85..1.15 = factor 1. In-car eye: box.z - 20.
 * Host-only (M8: the init site reads a per-car pair from the cosmetics row tail). CHI_C163=0: Driver 1's camera. */
#define C163_REF_Y 111
#define C163_REF_Z 495
static int32_t c163_scale(int32_t base, int32_t num, int32_t den) {
    if (den <= 0 || num <= 0) return base;
    if (num * 100 >= den * 85 && num * 100 <= den * 115) return base;    /* regular size: Driver 1 exactly */
    return (int32_t)(((int64_t)base * num + den / 2) / den);
}
/* C478 (Infrastructure #173 18.11., user probe 54: "D2 maps: chase camera a little further back than in D1 maps"): the Driver 2
 * cities are Driver 2's world x 1.32, and by the user's C210 rule (Q93 = B) that world is 1 / 1.11 of Driver 1's (a Driver 2 car
 * runs x 1.11 in a Driver 1 map). C163 gave a regular Driver 2 car Driver 1's words 1600 / -300 unchanged, i.e. the camera sat
 * 1.11 x too far for that world and its cars (the regular D2 car, colBox z 495, is 0.95 of Driver 1's 520 half length AND the
 * streets / buildings around it are 0.90 of Driver 1's). CHI_C478=1: in a Driver 2 city every chase pair (C163's live words and
 * C358's replay cuts) x 1000 / 1110: a regular car 1441 / -270 (Driver 2's own camera.c distance for its median civilian =
 * 1428 in our units), per-car scaling kept on top. Driver 1 maps untouched (C210 twins there keep Driver 1's camera).
 * Runtime, default OFF; host-only like C163 (M8: the same factor in the per-car pair the init site would read). */
static int c478_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C478"); v = e && *e == '1'; } return v; }
static int32_t c478_fit(int32_t v) {
    if (!c478_on() || d2_city() < 0) return v;
    return (int32_t)(((int64_t)v * 1000 + (v < 0 ? -555 : 555)) / 1110);
}
/* C509 (#173, user probe 54: Las Vegas ambulance "camera too close, the car fills the screen"): a TAKEN car (C204, ok == 2 below)
 * used the reference height C163_REF_Y (111) instead of its own colBox.vy: the ambulance (special, half length 578, colBox.vy
 * 202) got ratio 1594 / 1428 = 1.12 = inside the 0.85..1.15 'regular' band = Driver 1's 1600 / -300 (snapshot 41), while the
 * same car picked from the list gets 1.18. CHI_C509=1: the taken model's colBox.vy estimated from its own rest height (cosmetics
 * row wheel y, as C232: 0x800A0E20 + 100 m + 66) x 0.83 (all 39 Driver 2 packs: colBox.vy / rest height 0.75..0.90, median
 * 0.83; ambulance 229 -> 190) and (2) a height term for tall bodies: the ambulance picked from the list (ratio 1.18, 1888 / -353)
 * still filled the picture (box 1.82 x a sedan's height). c509_num: r = max(Driver 2's distance ratio rd, sqrt(rd x colBox.vy /
 * 111)) for every car taller than a regular one (colBox.vy > 1.15 x 111) with rd < 1.5; buses / fire engines (rd >= 1.5, framing approved with C163 v2) unchanged, regular cars
 * stay in C163's 0.85..1.15 band. Ambulance 1.47 (x C478: 2111 / -396), VW Combi 1.20, Tradesman 1.26. Used by C163 + C358.
 * Runtime, default OFF; beyond Driver 2 (Driver 2 raises only the height: carheight = colBox.vy x -3 + 85). */
static int c509_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C509"); v = e && *e == '1'; } return v; }
static int32_t c509_num(int32_t by, int32_t bz, int32_t den) {
    int32_t num = 2 * bz + by + 327;
    if (!c509_on() || by <= 0 || num >= den * 3 / 2) return num;
    double rd = (double)num / den, hr = by / (double)C163_REF_Y, r = sqrt(rd * hr);
    return (hr > 1.15 && r > rd) ? (int32_t)lround(r * den) : num;   /* only bodies taller than a regular car (Mini: unchanged) */
}
static int c609_known(int32_t d, int32_t h);            /* C609 (#198, chicago/u2/u2_c609.c): a pair C163 wrote earlier */
static void c609_note(int32_t d, int32_t h);
static void cam_vblank(int chi) {
    static int en = -1;
    static int32_t last_d, last_h;
    if (en < 0) { const char* e = getenv("CHI_C163"); en = !(e && *e == '0'); }
    int32_t fwd = 500;
    uint32_t c = psx_mod_read_word(0x8009683Cu) & 3u;
    int ok = en && ((chi && d2_city() >= 0) || d1pack_now()) && s_car_box_n == 12u && s_car_box[3 * c + 1] > 0 && s_car_box[3 * c + 2] > 0;
    int32_t pm = chi_c204_player_model(), pmz = 0;      /* C204 (Infrastructure #37): a taken car = its own model's camera */
    if (pm >= 1 && pm <= 4) pmz = (int16_t)psx_mod_read_half(CBXT + 8u * (uint32_t)pm + 2u);
    else if (pm == 5) pmz = (int32_t)(psx_mod_read_word(0x800933B0u) & 0xFFFFu);
    const int c684 = c684_on(), wide = c685_wide_now() && !c691_gta_now();   /* #238 C684 / C685 / C691 (chicago/c684/), default OFF */
    if (en && pm && ((chi && d2_city() >= 0) || c684) && pmz > 100 && pmz < 2000) ok = 2;   /* C684: a taken car's own box in any map */
    if (c684 && pm && ok != 2) ok = 0;                   /* C684: a taken car without its own box = a Driver 1 car: Driver 1's pair */
    int giant = c627_giant_car(0u);                      /* #204 C627 GIANT: distance / height / in-car eye x 1.5 (any map) */
    if (!ok && (giant || c684 || wide)) {                /* Driver 1's own camera words (1600 / -300, eye 500); GIANT x 1.5 */
        int32_t d = giant ? 2400 : 1600, h = giant ? -450 : -300, cd = (int32_t)psx_mod_read_word(0x80096A64u), ch = (int32_t)psx_mod_read_word(0x8008A1E0u);
        if (giant) fwd = c627_x15(520) - 20;
        if (wide) { d = c685_scale(d, c685_fd()); h = c685_scale(h, c685_fh()); }   /* #238 C685 WIDE VIEW */
        int mine = cd == last_d && ch == last_h && (giant || last_d != 0);   /* C684 / C685 alone: never the boot's zero words */
        if ((cd == 1600 && ch == -300) || mine || c609_known(cd, ch)) {
            if (cd != d || ch != h) {
                if ((int32_t)psx_mod_read_word(0x80096A60u) == cd) psx_mod_write_word(0x80096A60u, (uint32_t)d);
                psx_mod_write_word(0x80096A64u, (uint32_t)d);
                psx_mod_write_word(0x8008A1E0u, (uint32_t)h);
                c609_note(d, h);
                if (d != last_d || h != last_h) fprintf(stdout, "driver.chicago: %s chase camera distance %d height %d, in-car %d\n",
                                                        giant ? "C627 GIANT" : wide ? "C685 WIDE VIEW" : "C684 Driver 1", (int)d, (int)h, (int)fwd);
            }
            last_d = d; last_h = h;
        }
    }
    if (ok) {
        int32_t by = ok == 2 ? C163_REF_Y : s_car_box[3 * c + 1], bz = ok == 2 ? pmz : s_car_box[3 * c + 2];
        if (ok == 2 && c509_on()) {                      /* C509: the taken model's own height (rest height x 0.83) */
            int32_t rest = -(int32_t)(int16_t)psx_mod_read_half(0x800A0E20u + 100u * (uint32_t)pm + 66u) - 1;
            if (rest > 60 && rest < 2000) by = (rest * 83 + 50) / 100;
        }
        int32_t origin = -(int32_t)(int16_t)psx_mod_read_half(0x800A0E20u + 66u) - 1;
        int32_t den = 2 * C163_REF_Z + C163_REF_Y + 327, num = c509_num(by, bz, den);   /* C509: + height term (CHI_C509) */
        int32_t d = c478_fit(c163_scale(1600, num, den)), h = c478_fit(c163_scale(-300, num, den)), above = origin - h;
        if (giant) { d = c627_x15(d); h = c627_x15(h); bz = c627_x15(bz); }   /* #204 C627 GIANT */
        if (wide) { d = c685_scale(d, c685_fd()); h = c685_scale(h, c685_fh()); }   /* #238 C685 WIDE VIEW: the car's own pair x f */
        if (h > -40) h = -40;
        if (d < 600) d = 600;
        if (d > (wide ? 6000 : 4000)) d = wide ? 6000 : 4000;
        fwd = bz - 20;
        int32_t cd = (int32_t)psx_mod_read_word(0x80096A64u), ch = (int32_t)psx_mod_read_word(0x8008A1E0u);
        if ((cd == 1600 && ch == -300) || (cd == last_d && ch == last_h) || c609_known(cd, ch)) {   /* C609 (#198): + an earlier C163 pair */
            if (cd != d || ch != h) {
                if ((int32_t)psx_mod_read_word(0x80096A60u) == cd) psx_mod_write_word(0x80096A60u, (uint32_t)d);
                psx_mod_write_word(0x80096A64u, (uint32_t)d);
                psx_mod_write_word(0x8008A1E0u, (uint32_t)h);
                c609_note(d, h);                         /* C609 (#198, CHI_C609) */
                if (d != last_d || h != last_h)
                    fprintf(stdout, "driver.chicago: C163 chase camera distance %d height %d (%d above the road; box y %d z %d, origin %d), in-car %d%s\n",
                            (int)d, (int)h, (int)above, (int)by, (int)bz, (int)origin, (int)fwd,
                            ok == 2 ? (wide ? " (taken car, WIDE VIEW)" : " (taken car)") : wide ? " (WIDE VIEW)" : "");
            }
            last_d = d; last_h = h;
        }
    }
    if ((int32_t)psx_mod_read_word(0x80096A84u) != fwd) psx_mod_write_word(0x80096A84u, (uint32_t)fwd);
}
/* C164 / C165 (exe c165_patches: FUN_8001F490 reads TWST): per-model angular response = Driver 2's twistRateY / Z (inverse
 * yaw / pitch and roll inertia) scaled to Driver 1's 110 / 550 by the regular car's 224 / 1120. TWST 0x800937B0 = 8 x
 * {int16 twistY - 110, int16 (twistZ - twistY) - 440} by model byte (0 = player); zeros = Driver 1 exactly (Driver 1 cities,
 * regular-size cars: twistY 0.85..1.3 x the reference). Sources: the player's car pack HNDL (int16 twistRateY, twistRateZ,
 * Driver 2 units), the special's <lev>.spt.bin twist (Z = 5 Y when the level has no Z); AI models 1-4 = regular civilians /
 * cops. Dev: CHI_TWST_PLAYER=Y,Z forces the player's Driver 2 pair. Host-only (M8: the converter writes TWST per level / pack). */
#define TWST 0x800937B0u
int chi_c666_bus_twist(int32_t* y, int32_t* z);         /* C666 r2 (#224): chicago/c664/c664_snd.c */
uint32_t chi_c666_part(uint32_t w);                       /* C666 r3 (#224) test aid CHI_C666_TWPART */
static int32_t s_twst_spc_y, s_twst_spc_z;          /* the loaded special's Driver 2 pair (0 = none) */
static uint32_t c165_entry(int32_t ty, int32_t tz) {
    if (ty <= 0) return 0u;
    if (tz <= 0) tz = 5 * ty;
    if (ty * 100 >= 224 * 85 && ty * 100 <= 224 * 130) return 0u;   /* regular car: Driver 1's feel exactly */
    int32_t y = (110 * ty + 112) / 224, z = (550 * tz + 560) / 1120;
    if (y < 8) y = 8;
    if (z < y) z = y;
    return (uint32_t)(uint16_t)(int16_t)(y - 110) | (uint32_t)(uint16_t)(int16_t)((z - y) - 440) << 16;
}
static void cars_index_load(void);
/* the running D2 city's own car (index row flags 0x80): its pack's HNDL pair, read once per city */
static void own_car_twist(int32_t* y, int32_t* z) {
    static int city = -2; static int32_t cy, cz;
    if (city != s_assets_city) {
        city = s_assets_city; cy = cz = 0;
        cars_index_load();
        for (int i = 0; i < s_cars_n; i++) {
            if (s_cars[i].game != 2u || s_cars[i].city != (uint8_t)city || !(s_cars[i].flags & 0x80u)) continue;
            char path[256]; snprintf(path, sizeof path, "%scars/%s", ASSET_ROOT, s_cars[i].file);
            FILE* f = fopen(path, "rb");
            if (!f) break;
            uint8_t hd[12]; uint8_t ck[8];
            if (fread(hd, 1, 12, f) == 12u && !memcmp(hd, "CPK1", 4)) {
                uint32_t nck = (uint32_t)le32(hd + 8);
                for (uint32_t k = 0; k < nck && fread(ck, 1, 8, f) == 8u; k++) {
                    uint32_t sz = (uint32_t)le32(ck + 4);
                    if (!memcmp(ck, "HNDL", 4) && sz >= 4u) { uint8_t v[4]; if (fread(v, 1, 4, f) == 4u) { cy = le16(v); cz = le16(v + 2); } break; }
                    fseek(f, (long)((sz + 3u) & ~3u), SEEK_CUR);
                }
            }
            fclose(f);
            break;
        }
    }
    *y = cy; *z = cz;
}
static void twst_vblank(int chi) {
    static int en = -1, dev_y, dev_z;
    if (en < 0) {
        const char* e = getenv("CHI_C165"); en = !(e && *e == '0');
        e = getenv("CHI_TWST_PLAYER");
        if (e && *e) sscanf(e, "%d,%d", &dev_y, &dev_z);
    }
    uint32_t want[8] = { 0 };
    int d1p = d1pack_now();                              /* C177: a pack in a Driver 1 city: the player's pair only */
    if (en && ((chi && d2_city() >= 0) || d1p)) {
        int32_t py = dev_y, pz = dev_z;
        uint32_t n; const uint8_t* h;
        if (!py && pack_loaded() && (h = pack_chunk("HNDL", &n)) && n >= 4u) { py = le16(h); pz = le16(h + 2); }
        if (!py && !pack_loaded()) own_car_twist(&py, &pz);     /* the city's own car (Havana: the Mini) */
        want[0] = c165_entry(py, pz);
        { int pm = chi_c204_player_model(); if (pm) want[0] = pm == 5 ? c165_entry(s_twst_spc_y, s_twst_spc_z) : 0u; }   /* C204 1b */
        if (!d1p) want[5] = c165_entry(s_twst_spc_y, s_twst_spc_z);
    }
    {   /* C666 r2 (#224): ALL BUSES -> models 1..4 take the bus's Driver 2 inertia, every map (inert without CHI_C666_TW) */
        int32_t by, bz;
        if (en && chi_c666_bus_twist(&by, &bz)) for (int m = 1; m <= 4; m++) want[m] = chi_c666_part(c165_entry(by, bz));
    }
    static int twl = -1;                                 /* test aid CHI_C666_TWLOG=1 (#224): every TWST change with its game frame */
    if (twl < 0) { const char* e = getenv("CHI_C666_TWLOG"); twl = e && *e == '1'; }
    if (twl) {                                           /* + every 30 game frames: car 1..19 model byte (car +2) / AI record state */
        static uint32_t lf = 0xFFFFFFFFu; uint32_t fc = psx_mod_read_word(0x800970D8u);
        if (fc != lf && fc % 30u == 0u) {
            lf = fc; char b[200]; int k = snprintf(b, sizeof b, "driver.chicago: C666M f%u", (unsigned)fc);
            for (uint32_t c = 1; c < 20u; c++) k += snprintf(b + k, sizeof b - (size_t)k, " %u:%u/%u", (unsigned)c,
                (unsigned)psx_mod_read_byte(0x8009B0A4u + 0x18Cu * c + 2u), (unsigned)psx_mod_read_byte(0x80098950u + 0x50u * (c - 1u) + 1u));
            fprintf(stdout, "%s\n", b);
        }
    }
    for (uint32_t i = 0; i < 8u; i++)
        if (psx_mod_read_word(TWST + 4u * i) != want[i]) {
            if (twl) fprintf(stdout, "driver.chicago: C666W f%u vb TWST[%u] %08x -> %08x\n", (unsigned)psx_mod_read_word(0x800970D8u), (unsigned)i,
                             (unsigned)psx_mod_read_word(TWST + 4u * i), (unsigned)want[i]);
            psx_mod_write_word(TWST + 4u * i, want[i]);
        }
}
static void c637_cbx(int16_t want[24]);                 /* C637 (#208): chicago/c637/c637_slots.c */
static void cbx_vblank(int chi) {
    int16_t want[24];
    memset(want, 0, sizeof want);
    int t = s_chi_night ? 1 : 0;
    if (chi && d2_city() >= 0 && s_cbx_n[t]) {
        uint32_t c = psx_mod_read_word(0x8009683Cu) & 3u;
        for (int r = 0; r < s_cbx_n[t]; r++) {
            const int16_t* q = s_cbx[t][r];
            if (q[0] == 1 && q[1] == (int16_t)c && !chi_c204_player_model()) want[2] = q[6];
            if (q[0] == 0 && q[1] >= 1 && q[1] <= 4) { want[4 * q[1]] = q[3]; want[4 * q[1] + 1] = q[4]; want[4 * q[1] + 2] = q[6]; }
        }
    } else if (c210_d1_twin()) {                         /* C210 audit: the twin's body offset (CBOX centre z) in a Driver 1 map */
        uint32_t n; const uint8_t* c = pack_chunk("CBOX", &n);
        if (c && n >= 6u) want[2] = le16(c + 4);
    }
    {   /* C204 1b: car 0 drives a taken model: its box centre (the special's SPBO) */
        int pm = chi_c204_player_model();
        if (pm >= 1 && pm <= 4) want[2] = want[4 * pm + 2];
        else if (pm == 5) want[2] = (int16_t)psx_mod_read_half(0x800933B4u);
    }
    {   /* C221 (CHI_C204_LEFTBOX): the own car empty in car 24 keeps its box: entry 0's half sizes (read by model-0 cars outside
         * slot 0 only; c204_plugin.c own_box_step writes the same value at GlobalTimeStep's entry) */
        int32_t hx, hz, re;
        if (chi_c204_left_own_box(&hx, &hz, &re)) { want[0] = (int16_t)hx; want[1] = (int16_t)hz; }
    }
    c637_cbx(want);                                      /* C637 (#208): CBXT 1..4 = the bus's box */
    for (int i = 0; i < 12; i++) {
        uint32_t v = (uint16_t)want[2 * i] | (uint32_t)(uint16_t)want[2 * i + 1] << 16;
        if (psx_mod_read_word(CBXT + 4u * (uint32_t)i) != v) psx_mod_write_word(CBXT + 4u * (uint32_t)i, v);
    }
    {   /* C232 (Infrastructure #58, 07.11.; exe c232 YHB, zero block YH 0x80093980 = 8 int16 by model & 7): the car-car box's
         * half HEIGHT. Driver 1 uses 90 around every car's origin; a Driver 2 bus rests with its origin far above a low car's
         * (Rio bus wheel y -331 vs -97: 234 apart > 90 + 90) and the 3D box test missed every hit = a bus without collision.
         * Driver 2 (handling.c initOBox) sizes the box from the model's colBox; here: the model's rest height (its cosmetics
         * row's wheel y, 0x800A0E20 + 100 x model + 66), at least Driver 1's 90, so each box reaches from the road to twice
         * the origin height. Driver 2 cities (+ a Driver 2 pack twin in a Driver 1 map: entry 0 only); classic Driver 1 keeps
         * zeros = 90 (C61). Taken model (C204 1b): entry 0 = that model's. CHI_C232=0 off. */
        static int on = -1;
        if (on < 0) { const char* e = getenv("CHI_C232"); on = !(e && *e == '0'); }   /* default ON since #58 (c232_bus, c190); =0 off */
        int16_t yh[8];
        memset(yh, 0, sizeof yh);
        int d2c = chi && d2_city() >= 0, twin = c210_d1_twin();
        if (on && psx_mod_game_started() && (d2c || twin)) {
            for (int m = 0; m < 6; m++) {
                if (!d2c && m) break;
                int32_t h = -(int32_t)(int16_t)psx_mod_read_half(0x800A0E20u + 100u * (uint32_t)m + 66u);
                if (h > 90 && h < 2000) yh[m] = (int16_t)h;
            }
            int pm = chi_c204_player_model();
            if (d2c && pm >= 1 && pm <= 5) yh[0] = yh[pm];
        }
        for (int i = 0; i < 4; i++) {
            uint32_t v = (uint16_t)yh[2 * i] | (uint32_t)(uint16_t)yh[2 * i + 1] << 16;
            if (psx_mod_read_word(0x80093980u + 4u * (uint32_t)i) != v) psx_mod_write_word(0x80093980u + 4u * (uint32_t)i, v);
        }
    }
}
/* Sky (C10, Polish): the level init sets the sky number gp+0xD7C from CITY (CITY 3: 2, rain 3,
 * at 0x8004EDE0 / 0x8004EDEC / 0x8004EE00, then reads SKY.BIN); the package's SKY.BIN carries
 * Chicago's skies as 13 day, 14 night, 15 rain, so these immediates name them while Chicago is
 * chosen. */
/* C63: LA by day takes Design's LA day sky (SKY.BIN 16, in the package's relocated SKY.BIN, sidecar flag 4), else one
 * of Driver 1's day skies (Miami day 4, rain Miami rain 6); CHI_LADAY_SKY=n picks another (rain = n + 2 for Miami 4 /
 * NY 7 / SF 10) */
static uint32_t laday_sky(int rain) {
    static int sky = -1;
    if (sky < 0) { const char* e = getenv("CHI_LADAY_SKY"); sky = e && *e ? atoi(e) & 0xFF : (s_have_laday_sky ? 16 : 4); }
    return (uint32_t)(rain && (sky == 4 || sky == 7 || sky == 10) ? sky + 2 : sky);
}
static void sky_vblank(int chi) {
    static const uint32_t addr[3] = { 0x8004EDE0u, 0x8004EDECu, 0x8004EE00u };
    int c = chi && s_have_sky, d = la_day_active();
    if (!s_have_sky && !s_have_laday) return;
    for (int i = 0; i < 3; i++) {
        uint32_t la = i ? 3u : 2u;
        uint32_t want = 0x24020000u | (c ? s_sky_base + (i ? 2u : s_chi_night ? 1u : 0u) : d ? laday_sky(i) : la);
        uint32_t cur = psx_mod_read_word(addr[i]);
        uint32_t imm = cur & 0xFFFFu;
        if (cur != want && (cur & 0xFFFF0000u) == 0x24020000u
            && (imm == la || (imm >= 13u && imm < 64u) || imm == laday_sky(0) || imm == laday_sky(1)))   /* C126: any of the
            package's skies (13.. = Chicago, LA day, Havana, Las Vegas, Rio), not only Chicago's 13-15 */
            psx_mod_write_code_word(addr[i], want);   /* code immediates */
    }
}
/* C174: the running Take a Ride level's map (as the sky map numbers it; LA by day = 3), -1 for anything else */
static int wx_map_running(void) {
    if (chicago_active()) return s_assets_city >= 0 && s_assets_city < D2C_N ? 5 + s_assets_city : -1;
    uint32_t c = psx_mod_read_word(CITY_WORD);
    if (c == 3u) return s_virtual == V_LA ? (la_day_active() ? 3 : 2) : -1;
    return c == 0u ? 0 : c == 1u ? 1 : c == 5u ? 4 : -1;
}
static int s_wx_run = -1;
static void thunder_vblank(int raining);              /* C175 (sound section) */                                  /* the weather the running level was started with (-1 none) */
/* Q78 / Q79 music: each weather plays another city's whole song (normal + its chase) of the same game.
 * Driver 1 songs: Miami day 3 / night 4, San Francisco 5 / 6, Los Angeles night 7 (LA by day: 2), New York 0 / 1.
 * D1 rain: Miami -> NY night, LA -> SF night, SF -> Miami night, NY -> LA night (user Q78); dawn = another city's day
 * (Miami -> LA, SF -> NY, LA -> Miami, NY -> SF), dusk = another city's night, not the rain one (Miami -> SF, SF -> LA,
 * LA -> NY, NY -> Miami); snow = the own day song (Q79 rule; partners chosen by Infrastructure #7 as a fair rotation).
 * D2 (Chicago, Havana, Las Vegas, Rio): rain = the next city's night, dawn = the day of the city two on, dusk = the night of
 * the city three on (Q78). A target whose song the package lacks -> the own song (logged). */
static int wx_song(int map, int w) {
    static const int8_t d1[5][WX_N] = {          /* map 0 Miami, 1 SF, 2 LA night, 3 LA day, 4 NY */
        { 3, 4, 1, 2, 6, 3 }, { 5, 6, 4, 0, 7, 5 }, { 2, 7, 6, 3, 1, 2 }, { 2, 7, 6, 3, 1, 2 }, { 0, 1, 7, 5, 4, 0 } };
    if (map >= 0 && map <= 4) return d1[map][w];
    int c = map - 5;
    if (c < 0 || c >= D2C_N) return -1;
    int t = w == WX_RAIN ? (c + 1) % D2C_N : w == WX_DAWN ? (c + 2) % D2C_N : w == WX_DUSK ? (c + 3) % D2C_N : c;
    int night = w == WX_NIGHT || w == WX_RAIN || w == WX_DUSK;
    if (t != c && !s_have_city[t] && !(t == D2C_CHICAGO)) {
        fprintf(stdout, "driver.chicago: C174 music: %s's song not in the package, own song\n", s_d2c[t].name);
        t = c; night = w == WX_NIGHT || w == WX_RAIN;
    }
    return (int)s_d2c[t].song_base + night;
}
/* at a Take a Ride level start's mission parse (before the reset-free part of the level init reads the words): the weather
 * effects, the sky (SKYO) and the song; returns the song or -1 (no weather) */
static int wx_apply(uint32_t parsed) {
    int map = wx_map_running(), w = s_wx;
    int fam = map == 3 ? 2 : map;
    int surv = dg_mission(parsed);                       /* C181: Driving Game scripts are day-only: night = opcode 0x1F's flag */
    if (race_mission(parsed)) {                           /* a race script sets CITY itself (opcode 22) after this parse entry */
        map = race_map();
        if (map == 2 && s_la_day && s_la_day_sel && s_have_laday) map = 3;
        fam = map == 3 ? 2 : map;
    }
    if (surv) fprintf(stdout, "driver.chicago: C181 driving game %#x: map %d, weather %d (picked on map %d)\n", (unsigned)parsed, map, w, s_wx_map);
    if (surv && s_slot_enabled && !s_classic && map >= 0 && fam == s_wx_map && wx_is_night(w) && (map == 0 || map == 1 || map == 4))   /* D1 day scripts; D2 / LA: own night level */
        psx_mod_write_word(0x80096850u, 1u);
    int c706_day = w == WX_DAY && map >= 0 && map < 9 && s_skm_state == 1 && s_skm_alt[map][w] && chi_beta_on("beta-skies");
                                                         /* C706 (#254): a beta Day sky row (New York) also goes through SKYO */
    if (!s_slot_enabled || s_classic || ((parsed < 0x78u || parsed > 0x7Eu) && !surv) || map < 0 || (w < WX_RAIN && !c706_day) || fam != s_wx_map) {
        s_wx_run = -1;
        if (psx_mod_read_word(C174_SKYO)) psx_mod_write_word(C174_SKYO, 0);
        return -1;
    }
    if (w == WX_RAIN) psx_mod_write_byte(0x80096AA8u, 0x80u);
    if (w == WX_SNOW) psx_mod_write_byte(0x80096AA9u, 0x80u);
    if (w == WX_DAWN) { psx_mod_write_word(0x800977A8u, 1u); psx_mod_write_word(0x80096850u, 1u); }
    if (w == WX_DUSK) psx_mod_write_word(0x800977A4u, 1u);
    uint32_t sky = s_skm_state == 1 && map < 9 && s_skm_sky[map][w] ? 0x100u | (uint32_t)(s_skm_sky[map][w] - 1u) : 0u;
    if (sky && s_skm_alt[map][w] && !chi_beta_on("beta-skies"))   /* C706 (#254): beta sky row, Mods beta skies off -> retail */
        sky = 0x100u | (uint32_t)(s_skm_alt[map][w] - 1u);
    psx_mod_write_word(C174_SKYO, sky);
    s_wx_run = w;
    int song = wx_song(map, w);
    fprintf(stdout, "driver.chicago: C174 weather %s (map %d): sky %d, song %d\n", wx_name(w), map, sky ? (int)(sky & 0xFFu) : -1, song);
    return song;
}
/* C689 (#242, CHI_C689=1): a lighter snow sky. The Driver 2 rain images are dark storm clouds (measured sky means: Chicago
 * ~110, Havana ~96, Rio ~87, Las Vegas ~206); snowy daylight wants a pale overcast. DrawSkyDome's colour FUN_8004F200 sets the
 * dome multipliers 0x800974DC / F0 / F4 to 0x80 when it does not rain (code word 0x8004F334 'addiu v0, zero, 0x80'): while a
 * Driver 2 city runs Snow that immediate = the city's factor (default Chicago 0xB0, Havana 0xB8, Las Vegas 0x80 = as is, Rio
 * 0xD0; CHI_C689_SKY=c,h,v,r hex overrides), and the fill colour above the dome (0x80097090, LoadSky's FILP entry = the image's
 * zenith) gets the same factor. Render-only (no game state). Driver 1 snow / every other weather: 0x80 (Driver 1's word). PS1
 * path: the immediate + the fill word are guest data a level-init stub could write (M8 note: host vblank today). */
static void c689_sky_vblank(int on) {
    static int mult[4] = { -1, 0, 0, 0 };
    if (mult[0] < 0) {
        static const int def[4] = { 0xB0, 0xB8, 0x80, 0xD0 };
        const char* e = getenv("CHI_C689_SKY");
        unsigned v[4];
        int n = e && *e ? sscanf(e, "%x,%x,%x,%x", &v[0], &v[1], &v[2], &v[3]) : 0;
        for (int i = 0; i < 4; i++) mult[i] = i < n && v[i] >= 0x40u && v[i] <= 0xFFu ? (int)v[i] : def[i];
    }
    int c = s_assets_city;
    int m = on && c >= 0 && c < 4 ? mult[c] : 0x80;
    uint32_t cur = psx_mod_read_word(0x8004F334u), want = 0x24020000u | (uint32_t)m;
    if ((cur & 0xFFFFFF00u) == 0x24020000u && cur != want) psx_mod_write_code_word(0x8004F334u, want);
    uint32_t sky = psx_mod_read_word(0x800974ECu) & 0xFFu;
    if (on && m != 0x80 && s_skm_state == 1 && sky < s_c689_nsky && psx_mod_game_started()) {
        uint32_t src = psx_mod_read_word(s_skm_fill_blk + 4u * sky), fill = 0;
        for (int k = 0; k < 3; k++) {
            uint32_t ch = ((src >> (8 * k)) & 0xFFu) * (uint32_t)m >> 7;
            fill |= (ch > 255u ? 255u : ch) << (8 * k);
        }
        if ((psx_mod_read_word(0x80097090u) & 0xFFFFFFu) != fill) psx_mod_write_word(0x80097090u, fill);
    }
}
/* every vblank: the moved fill table (FILP) and, while a Driver 2 city runs a weather, Driver 2's look: rain at night =
 * plain night brightness (0x80023C6C 0x4E -> 0x80) without the rain darkening of the sky (0x8004F330 0x3C -> 0x80); dusk
 * from 96 down to 45 as Driver 2 (0x80023BC0 0x80 -> 0x60, floor 0x80023BD8 / BE0 0x1A -> 0x2D). Code immediates. */
static void weather_vblank(int chi) {
    if (psx_mod_read_word(0x800932C8u) != 0x8F87CC30u) return;   /* not before the exe + mod plan are in RAM (BIOS boot) */
    uint32_t fp = s_skm_state == 1 ? s_skm_fill_blk : 0u;
    if (psx_mod_read_word(C174_FILP) != fp) psx_mod_write_word(C174_FILP, fp);
    static const uint32_t rain_w[][3] = { { 0x80023C6Cu, 0x2402004Eu, 0x24020080u }, { 0x8004F330u, 0x2402003Cu, 0x24020080u } };
    static const uint32_t dusk_w[][3] = { { 0x80023BC0u, 0x24020080u, 0x24020060u }, { 0x80023BD8u, 0x2842001Au, 0x2842002Du },
                                          { 0x80023BE0u, 0x2402001Au, 0x2402002Du } };
    int run = psx_mod_game_started() ? s_wx_run : -1;
    thunder_vblank(run == WX_RAIN);                       /* C175 */
    switch_words(rain_w, 2, chi && run == WX_RAIN);
    switch_words(dusk_w, 3, chi && run == WX_DUSK);
    c689_sky_vblank(chi && run == WX_SNOW && c689_on());   /* C689 (#242) */
}
/* EXPERIMENT ONLY (CHI_C45=1), not a fix: the wait below is deliberate. 0x80032F98 only asks to
 * wait while an AREA load runs (0x800969E8) and the car is within ~6 cells of the boundary towards
 * the new area (gp+0xAC0): it keeps the car out of the new area until its pages / models arrived.
 * Skipping it (part 2) lets the car in with stale textures / models. Real fix: area loads that
 * finish before the car gets there (earlier start, fewer bytes); see design_c45.md.
 * C45 loading stalls (13.10., chicago/design_c45.md): Driver 1's spool-sync loop 0x800334B4 waits
 * (VSync loop 0x80033534..0x800335B4) until the WHOLE spool queue is empty (busy flag 0x800972D4)
 * when the car needs the next region; at an area switch the area's pages + models sit ahead of the
 * region data. While Chicago is loaded: (1) the region entries (type 0, read as one stream) are
 * moved right behind the entry being read, and (2) the loop reads a "region data pending" word
 * instead of the busy flag. The two loop loads are guest instructions (PS1-native: the word lives
 * in main RAM, gp+0x2170, unused by the exe); the queue reorder and the pending word are kept by
 * this plugin for now (host-only prototype; guest-code version once validated, M8). */
#define SPOOL_QUEUE   0x800A7BA4u   /* 16-byte entries: +0 type (0 region, 1 page, 3 models), +2 sectors */
#define SPOOL_READ    0x800969ECu   /* index of the entry being read */
#define SPOOL_WRITE   0x800972B0u   /* next free index */
#define REGION_PENDING 0x800988E0u  /* gp+0x2170 */
#define SPOOL_MAX     59u           /* queue capacity (pair table at 0x800A7F54 follows) */
static const uint32_t s_c45_words[][3] = {      /* address, original, Chicago */
    { 0x8003351Cu, 0x8F820B64u, 0x8F822170u },   /* lw v0, 0xb64(gp) -> lw v0, 0x2170(gp): enter the wait */
    { 0x800335ACu, 0x8F820B64u, 0x8F822170u },   /* the same for the loop condition */
};
static int c45_enabled(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C45"); on = e && *e == '1'; }   /* off: see below */
    return on;
}
static void spool_entry(uint32_t i, uint32_t w[4]) {
    for (int k = 0; k < 4; k++) w[k] = psx_mod_read_word(SPOOL_QUEUE + 16u * i + 4u * (uint32_t)k);
}
static void spool_put(uint32_t i, const uint32_t w[4]) {
    for (int k = 0; k < 4; k++) psx_mod_write_word(SPOOL_QUEUE + 16u * i + 4u * (uint32_t)k, w[k]);
}
static void c45_vblank(int chi) {
    int on = chi && c45_enabled();
    switch_words(s_c45_words, sizeof s_c45_words / sizeof s_c45_words[0], on);
    if (!on) return;
    uint32_t r = psx_mod_read_word(SPOOL_READ), w = psx_mod_read_word(SPOOL_WRITE);
    if (w > SPOOL_MAX || r > w) { psx_mod_write_word(REGION_PENDING, 0); return; }   /* reset / inconsistent: hands off */
    /* (1) region block first. The reader runs on into the next entry without a new start only
     * inside a region block (0x80034CE0); pages and models are one entry per read, so entries
     * behind a non-region entry being read can be reordered safely. */
    if (r < w && (psx_mod_read_word(SPOOL_QUEUE + 16u * r) & 0xFFu) != 0u && r + 2u < w) {
        uint32_t ins = r + 1u, k = ins;
        while (k < w && (psx_mod_read_word(SPOOL_QUEUE + 16u * k) & 0xFFu) != 0u) k++;
        if (k < w && k > ins) {                        /* region block k..e-1 behind non-region entries */
            uint32_t e = k;
            while (e < w && (psx_mod_read_word(SPOOL_QUEUE + 16u * e) & 0xFFu) == 0u) e++;
            uint32_t n = e - k, blk[8][4], mv[4];
            if (n <= 8u) {
                for (uint32_t j = 0; j < n; j++) spool_entry(k + j, blk[j]);
                for (uint32_t j = k; j-- > ins;) { spool_entry(j, mv); spool_put(j + n, mv); }
                for (uint32_t j = 0; j < n; j++) spool_put(ins + j, blk[j]);
                fprintf(stdout, "driver.chicago: C45 region data (%u entries) moved from %u to %u (read %u, write %u)\n",
                        (unsigned)n, (unsigned)k, (unsigned)ins, (unsigned)r, (unsigned)w);
            }
        }
    }
    {   /* diagnostics: the queue whenever its length changes during an area load */
        static uint32_t last_w = 0xFFFFFFFFu, last_r = 0xFFFFFFFFu;
        if (psx_mod_read_word(0x800969E8u) && (w != last_w || r != last_r) && getenv("CHI_C45_LOG")) {
            char q[200]; int n = 0;
            for (uint32_t i = r; i < w && i < r + 24u && n < 180; i++) {
                uint32_t e = psx_mod_read_word(SPOOL_QUEUE + 16u * i);
                n += snprintf(q + n, sizeof q - (size_t)n, "%u:%u ", (unsigned)(e & 0xFFu), (unsigned)(e >> 16));
            }
            q[n] = 0;
            fprintf(stdout, "driver.chicago: C45 queue r %u w %u: %s\n", (unsigned)r, (unsigned)w, q);
        }
        last_w = w; last_r = r;
    }
    /* (2) region data pending: a region entry still queued or being read */
    uint32_t pending = 0;
    for (uint32_t i = r; i < w && !pending; i++)
        if ((psx_mod_read_word(SPOOL_QUEUE + 16u * i) & 0xFFu) == 0u) pending = 1;
    psx_mod_write_word(REGION_PENDING, pending);
}
/* C38 Play Again hang (13.10./14.10., FAN dumps 221640 / 225502): the region road/cell table decoder
 * 0x80035558 runs inside the CD callback (interrupt context); after a restart it can meet stale data
 * whose format word is not 0/1/2 and then printf "Ulp!!! error" from the interrupt - the CD interrupt
 * is never acknowledged, the reader stops, the spool-done wait 0x80033AF8 never ends (exception storm).
 * An unknown format now takes the format-0 path (cells filled 0xFFFF = empty), as for a region
 * without data. All cities (C38 also hit NY). One guest word; plugin switch now, exe patch later (M8). */
static const uint32_t s_c38_words[][3] = {
    { 0x80035670u, 0x14A20026u, 0x14A2FFCDu },   /* bne a1,v0,error(0x8003570C) -> bne a1,v0,fill-empty(0x800355A8) */
};
/* C45 test tool (16.10., test copies only: env CHI_TEST_POSE = a file path, unset = off): holds the player car at
 * the pose in that file ("x y z angle" in world units / 4096ths of a turn, re-read every 6 vblanks; no file or a bad
 * line = hands off) and re-applies it every vblank (position, matrix, quaternion, zero velocities), so the chase
 * camera settles on the same view every run (deterministic camera test, scratch c45cam.py). Host-only test aid. */
static void test_pose_vblank(void) {
    static int init, on, have, tick;
    static char path[512];
    static int32_t px, py, pz, pa;
    if (!init) {
        const char *e = getenv("CHI_TEST_POSE");
        init = 1;
        if (e && *e) { on = 1; snprintf(path, sizeof path, "%s", e); }
    }
    if (!on) return;
    if ((tick++ % 6) == 0) {
        FILE *f = fopen(path, "r");
        int a, b, c, d;
        have = 0;
        if (f) {
            if (fscanf(f, "%d %d %d %d", &a, &b, &c, &d) == 4) { px = a; py = b; pz = c; pa = d; have = 1; }
            fclose(f);
        }
    }
    /* C40 (24.10.): any city (Miami dense spots for the FPS comparison); still test copies only (env CHI_TEST_POSE) */
    if (!have || !psx_mod_game_started() || psx_mod_read_word(0x8009B0BCu) == 0u) return;
    const uint32_t B = 0x8009B0A4u;
    double ang = 2.0 * 3.14159265358979 * (double)pa / 4096.0;
    int16_t c = (int16_t)lround(4096.0 * cos(ang)), sn = (int16_t)lround(4096.0 * sin(ang));
    int16_t m[9] = { c, 0, sn, 0, 4096, 0, (int16_t)-sn, 0, c };
    for (int k = 0; k < 9; k++) psx_mod_write_half(B + 4u + 2u * (uint32_t)k, (uint16_t)m[k]);
    int32_t w[16] = { px, py, pz, px * 16, py * 16, pz * 16, 0, (int32_t)lround(4096.0 * sin(ang / 2.0)), 0,
                      (int32_t)lround(4096.0 * cos(ang / 2.0)), 0, 0, 0, 0, 0, 0 };
    for (int k = 0; k < 16; k++) psx_mod_write_word(B + 0x18u + 4u * (uint32_t)k, (uint32_t)w[k]);
}
/* C92 test aid (test copies only, env CHI_TEST_OC=<file>): the file holds a CPU percent (100..400) that is applied at
 * once, so a runner test can record with the overclock on and replay with it off in one session. Host-only. */
static void test_oc_vblank(void) {
    static int init, on; static char path[512]; static uint32_t tick;
    if (!init) { const char* e = getenv("CHI_TEST_OC"); init = 1; if (e && *e) { on = 1; snprintf(path, sizeof path, "%s", e); } }
    if (!on || (tick++ % 10u) != 0u) return;
    FILE* f = fopen(path, "r");
    int v;
    if (f) { if (fscanf(f, "%d", &v) == 1) psx_mod_set_cpu_overclock((uint32_t)v); fclose(f); }
}
/* M3: a Driver 2 city's own start heading (sidecar word 54; Havana 1025 = D2's Take a Drive rotation). LA's Take a Ride
 * script spawns the car with LA's heading; on the first frames of a level start (car still at the start, not moving)
 * the plugin turns it in place: orientation matrix, quaternion (+0x30) and heading (+0xF8), as the runner pose tool does.
 * Once per level start (the game frame counter going back re-arms it). Host-only (M8: the heading in the mission script
 * or a per-city start table). */
/* C188: the turn ran per vblank, i.e. at a different game-frame phase in a replay (flat quaternion, velocities and the
 * sub-unit position written between other frames) -> the replayed player sat 1 unit off and Driver 2's ping-ins / traffic
 * drifted from it. Now the same rule once per game frame at GlobalTimeStep's entry (before the physics; deterministic):
 * start_heading_frame. CHI_C188=0: the vblank as before. (Havana / Rio 1025: Driver 1's own start quaternion reads back as
 * 1024, so the turn is still needed there.) */
static int c188_on(void);
struct StartTurn { uint32_t last_fc, done; };
static void start_heading_step(struct StartTurn* st) {
    uint32_t fc = psx_mod_read_word(0x800970D8u);
    if (fc < st->last_fc) st->done = 0;
    st->last_fc = fc;
    /* #77 (review 6): a D2 mission's own heading applies also where the city's sidecar heading is 0 / missing (the
     * !s_start_rot return came before u2_start); u2_start is 0 outside a D2 mission = unchanged for every other start */
    int32_t u2p[2], rot = s_start_rot;
    int u2s = !st->done && fc <= 60u && u2_start(&u2p[0], &u2p[1], &rot);
    if (st->done || (!s_start_rot && !u2s) || !chicago_active() || !psx_mod_game_started() || fc > 60u) return;
    const uint32_t B = 0x8009B0A4u;
    int32_t x = (int32_t)psx_mod_read_word(B + 0x18u), y = (int32_t)psx_mod_read_word(B + 0x1Cu), z = (int32_t)psx_mod_read_word(B + 0x20u);
    if (x == 0 && z == 0) return;
    const int32_t* cs = s_chi_night ? s_chi_start_n : s_chi_start;
    if (u2s) cs = u2p;                                   /* C268 U1: the D2 mission's start / rotation */
    if (labs((long)(x - cs[0])) > 400 || labs((long)(z - cs[1])) > 400) { st->done = 1; return; }
    if (fc >= 12u && (psx_mod_read_word(B + 0xF8u) & 4095u) == (uint32_t)(rot & 4095)) { st->done = 1; return; }   /* C156 */
    double ang = 2.0 * 3.14159265358979 * (double)rot / 4096.0;
    int16_t c = (int16_t)lround(4096.0 * cos(ang)), sn = (int16_t)lround(4096.0 * sin(ang));
    int16_t m[9] = { c, 0, sn, 0, 4096, 0, (int16_t)-sn, 0, c };
    for (int k = 0; k < 9; k++) psx_mod_write_half(B + 4u + 2u * (uint32_t)k, (uint16_t)m[k]);
    int32_t w[16] = { x, y, z, x * 16, y * 16, z * 16, 0, (int32_t)lround(4096.0 * sin(ang / 2.0)), 0,
                      (int32_t)lround(4096.0 * cos(ang / 2.0)), 0, 0, 0, 0, 0, 0 };
    for (int k = 0; k < 16; k++) psx_mod_write_word(B + 0x18u + 4u * (uint32_t)k, (uint32_t)w[k]);
    psx_mod_write_word(B + 0xF8u, (uint32_t)(rot & 4095));
    if (fc < 12u) return;                             /* held over the first frames (the spawn settles them) */
    st->done = 1;
    fprintf(stdout, "driver.chicago: start heading %d (frame %u)\n", (int)rot, (unsigned)fc);
}
static void start_heading_vblank(void) {
    static struct StartTurn st;
    if (!c188_on()) start_heading_step(&st);
}
static void start_heading_frame(void) {
    static struct StartTurn st = { 0xFFFFFFFFu, 0 };
    static uint32_t seen = 0xFFFFFFFFu;
    uint32_t fc = psx_mod_read_word(0x800970D8u);
    if (!c188_on() || fc == seen) return;            /* once per game frame */
    seen = fc;
    start_heading_step(&st);
}
/* C132 (user: the Driver 2 night look; D2 cities at night only, CHI_C132_LOOK=0 = off). D2 cities run their nights with
 * Driver 1's night flag 0 and LOOK_CITY 3, so Driver 1 draws them with its DAY facing colours and LA's night car colour:
 * (a) FUN_8002D0F4's day branch loads the 8 facing colours 0x808080 / 0x707070 / 0x606060 / 0x505050 / 0x404040 (scratchpad
 *     0x1F800024..43, by 45-degree facing): D2 draws night buildings flat (draw.c SetupPlaneColours: every plane = ambient
 *     0x80) -> the four darker immediates become 0x808080 while a D2 night runs;
 * (b) DrawCar (FUN_8003A698) forces the car colour word 0x800971A0 to 0x282828 for LOOK_CITY 3 at night (LA's night):
 *     D2's night cars are lit at 880 / 905 of 3200 (cars.c night_colours) -> 0x242323 (R / G 35, B 36).
 * Host-written code immediates like the glows (M8: a guest flag word / data words instead). */
static const uint32_t s_night_look_words[][3] = {    /* address, Driver 1, D2 night */
    { 0x8002D46Cu, 0x3C060070u, 0x3C060080u }, { 0x8002D470u, 0x34C67070u, 0x34C68080u },
    { 0x8002D474u, 0x3C040060u, 0x3C040080u }, { 0x8002D478u, 0x34846060u, 0x34848080u },
    { 0x8002D47Cu, 0x3C020050u, 0x3C020080u }, { 0x8002D480u, 0x34425050u, 0x34428080u },
    { 0x8002D484u, 0x3C030040u, 0x3C030080u }, { 0x8002D488u, 0x34634040u, 0x34638080u },
    { 0x8003A6D0u, 0x3C020028u, 0x3C020024u }, { 0x8003A6D4u, 0x34422828u, 0x34422323u },
};
/* C318 (#97, user 10.11.: "driver 2 maps differ in brightness from driver 2 ... chicago looks too bright"; CHI_C318=0 = off, default
 * ON since 10.11. 23:59): by day (no rain) a D2 city gets Driver 2's own day plane colours and sprite level. Driver 2 draw.c SetupPlaneColours
 * (gWeather 0, TIME_DAY, ambient 128): planes 0..7 = 128, 120, 103, 52, 48, 52, 103, 120 (r * 120 >> 7, * 103 >> 7, * 13 >> 5,
 * * 3 >> 3); Driver 1's day branch FUN_8002D0F4 = 0x80, 0x70, 0x60, 0x50, 0x40, 0x50, 0x60, 0x70 (same index order): its shaded
 * faces were 1.3-1.5x too bright (Chicago west wall measured 1.38x). Driver 2 DrawSprites: day lightLevel = (lightdd >> 18) +
 * 32 = 80 -> trees at 80 / 128; Driver 1 draws them at 0x80 (1.27-1.46x measured) -> 0x2C505050. Same code words as C132 / C301
 * (they accept each other's values). M8: host code words (guest: per-city flag + the immediates as data). */
static const uint32_t s_c318_face[8] = { 0x3C060078u, 0x34C67878u, 0x3C040067u, 0x34846767u,
                                         0x3C020034u, 0x34423434u, 0x3C030030u, 0x34633030u };
static int c318_day(int chi) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C318"); on = !(e && *e == '0'); }
    return on && chi && !s_chi_night && psx_mod_read_byte(0x80096AA8u) == 0;
}
static void night_look_vblank(int chi) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C132_LOOK"); on = !(e && *e == '0'); }
    int col = on && chi && s_chi_night ? 2 : 1, day = c318_day(chi);
    for (unsigned i = 0; i < sizeof s_night_look_words / sizeof s_night_look_words[0]; i++) {
        uint32_t dv = i < 8 ? s_c318_face[i] : s_night_look_words[i][1];
        uint32_t cur = psx_mod_read_word(s_night_look_words[i][0]), want = col == 2 ? s_night_look_words[i][2] : day ? dv : s_night_look_words[i][1];
        if (cur != want && (cur == s_night_look_words[i][1] || cur == s_night_look_words[i][2] || cur == dv))
            psx_mod_write_code_word(s_night_look_words[i][0], want);   /* code: the executable-RAM path (native blocks) */
    }
    /* (c) glow kind 4 = SLIGHT02 (exe_patches c132_patches: cave K4, words LX4 / LY4 0x80093640 / 44): CITY 3's table count
     * 0x8008AE68 = 5 only while a city whose level keeps SLIGHT02 resident is chosen (Las Vegas, vegas5 keeps it in memory), else Driver 1's 4
     * (the 5th entry would keep model id 0 where nothing resolves it). */
    int k4 = s_slot_enabled && s_virtual == V_VEGAS && on;
    uint32_t cnt = k4 ? 5u : 4u;
    if (psx_mod_read_word(0x8008AE68u) != cnt) psx_mod_write_word(0x8008AE68u, cnt);
    int32_t lx = k4 ? 771 : 0, ly = k4 ? -2126 : 0;          /* vegas5: SLIGHT02 head (815, -2156) + (-44, +30) */
    if ((int32_t)psx_mod_read_word(0x80093640u) != lx) psx_mod_write_word(0x80093640u, (uint32_t)lx);
    if ((int32_t)psx_mod_read_word(0x80093644u) != ly) psx_mod_write_word(0x80093644u, (uint32_t)ly);
}
/* C301 (#97, user 10.11.: "Las Vegas at night looks very weird compared to Driver 2"; D2 cities at night only, CHI_C301=0 =
 * off). Compared with REDRIVER2 shots at the same spots (devtest/infra97_r2):
 * (a) headlight ground pools: Driver 1's FUN_80040BAC sets the pool brightness 0x80097484 = lights x 5 x 16 (sll 4 at
 *     0x8004120C; 2 lights = 160, pure white vertex 1 of 4 additive G4 quads, FUN_8002B9BC). Driver 2's PlacePoolForCar
 *     (debris.c) uses brightness = lights x 5 and colour (128, 120, 110) x brightness >> 4 (cosmetic.c AddNightLights /
 *     cars.c in-car) = (80, 75, 68) for 2 lights, the same sQuad shape (shadow.c: vertex 1 lit, others 0). -> sll 3:
 *     80 grey (the warm tint is not ported: FUN_8002B9BC writes one byte for r, g, b).
 * (b) tree / billboard sprites: Driver 1 draws them with 0x2C808080 (FUN_8002D7C4, night flag 0), the converter darkens
 *     their night textures x1/3 (C128) = 0.33; Driver 2's DrawSprites spriteColour = lightLevel / 3 with lightLevel =
 *     (lightdd >> 18) + 32 = 80 -> 26 / 128 = 0.20 (draw.c; Chicago x2 = its 'level bug', not copied: Chicago keeps 0.33
 *     as approved with Q73). -> 0x2C4E4E4E (78 = 26 x 3) for Havana / Las Vegas / Rio.
 * (c) smoke / debris: Driver 1's DrawSmoke (FUN_80048E88) and Setup_Debris (0x800479BC) test the night flag 0x80096850 like
 *     Driver 2's DrawSmoke / Setup_Debris test gNight / TIME_NIGHT (debris.c: smoke transparency / 2 instead of full or / 4
 *     -> / 8, debris colour / 2); D2 nights run with the flag 0 (C132), so the white exhaust / damage smoke and debris stayed
 *     day-bright -> those four 'lw v0, 0x6850(v0)' read 1 (addiu v0, zero, 1) during a D2 night (all four D2 cities).
 * Host-written code words like C132 (M8: guest flag word or the cave reading a per-city table). */
static const uint32_t s_c301_words[][3] = {        /* address, Driver 1, D2 night */
    { 0x8004120Cu, 0x00021100u, 0x000210C0u },                                   /* (a) sll v0,v0,4 -> sll v0,v0,3 */
    { 0x8002DA10u, 0x3C022C80u, 0x3C022C4Eu }, { 0x8002DA18u, 0x34428080u, 0x34424E4Eu },   /* (b) sprite colour */
    { 0x80048FF8u, 0x8C426850u, 0x24020001u }, { 0x80049130u, 0x8C426850u, 0x24020001u },   /* (c) smoke gNight */
    { 0x800491B0u, 0x8C426850u, 0x24020001u }, { 0x800479BCu, 0x8C426850u, 0x24020001u },   /* (c) smoke, debris */
};
static void c301_vblank(int chi) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C301"); on = !(e && *e == '0'); }
    int day = c318_day(chi);
    for (unsigned i = 0; i < sizeof s_c301_words / sizeof s_c301_words[0]; i++) {
        int d2 = on && chi && s_chi_night && ((i != 1 && i != 2) || s_virtual != V_CHICAGO);
        uint32_t dv = i == 1 ? 0x3C022C50u : i == 2 ? 0x34425050u : s_c301_words[i][1];   /* C318: day sprite level 80 */
        uint32_t cur = psx_mod_read_word(s_c301_words[i][0]), want = d2 ? s_c301_words[i][2] : day ? dv : s_c301_words[i][1];
        if (cur != want && (cur == s_c301_words[i][1] || cur == s_c301_words[i][2] || cur == dv))
            psx_mod_write_code_word(s_c301_words[i][0], want);
    }
}
/* C134 (Polish 28.10.: Vegas downtown 'colour noise'): Driver 1 never clears the frame (its sky + ground tiles always cover
 * it); Driver 2 cities have spots without ground geometry, so the previous VRAM content showed there (the noise at the
 * Fremont start = garbage that was never drawn over). C134 cleared every frame to black (isbg = 1 in both DRAWENVs
 * 0x800BDFB4 / 0x800BE034: isbg +0x18, r0 g0 b0 +0x19..1B).
 * C142 (user review d2 cities 6: unloaded areas / 'loading zones' became a black void; keep Driver 1's look where the
 * last frame stays): Driver 2 itself never clears either (REDRIVER2 system.c SetDefDrawEnv: isbg 0). So the clear is now
 * one-shot: for CLEAR_VBL vblanks after a D2 level starts running (in-level heartbeat rising edge) both buffers clear to
 * the level's fog colour (0x80097138, 0x00BBGGRR, set at level init), which wipes the old VRAM garbage; then isbg = 0 as
 * in Driver 1 / 2 (never-drawn spots keep the fog colour until something is drawn there, then show the last frame).
 * D1 cities: isbg 0 as before. CHI_C134=0: off; CHI_C142=0: C134's clear every frame. (M8: a guest data word.) */
#define CLEAR_VBL 6u
static void clear_bg_vblank(int chi) {
    static int on = -1, every = -1;
    if (on < 0) { const char* e = getenv("CHI_C134"); on = !(e && *e == '0'); }
    if (every < 0) { const char* e = getenv("CHI_C142"); every = e && *e == '0'; }
    static int was_in;
    static uint32_t left;
    int in_level = s_lvl_seen && s_vbl_n - s_lvl_beat <= LVL_BEAT_MAX;
    if (chi && in_level && !was_in) left = CLEAR_VBL;            /* a D2 level started running */
    was_in = chi && in_level;
    int clear = on && chi && (every || left > 0u);
    if (left) left--;
    uint32_t fog = psx_mod_read_word(0x80097138u) & 0x00FFFFFFu;
    static const uint32_t env[2] = { 0x800BDFB4u, 0x800BE034u };
    for (int i = 0; i < 2; i++) {
        uint32_t a = env[i] + 0x18u, w = psx_mod_read_word(a);    /* isbg | r0 << 8 | g0 << 16 | b0 << 24 */
        if (psx_mod_read_half(env[i] + 4u) != 0x200u) continue;    /* not a DRAWENV (yet) */
        uint32_t want = clear ? (1u | (every ? 0u : fog << 8)) : 0u;
        if (w != want && (w & 0xFFu) <= 1u) psx_mod_write_word(a, want);
    }
}
/* C147 (2) (Polish C146: Driver 2's neon cycles, ours was static): REDRIVER2 objanim.c ColourCycle, per game frame while
 * not paused (D2: StepSim then ColourCycle unless fast-forward): nothing while an area loads (phase back to 0), odd frames
 * skipped; phase 0 reads each cycling texture's 16-entry CLUT row from VRAM, later even frames rotate entry start..stop
 * down by one (old start at stop) for both ranges when (cycle_timer & speed) == 0 and upload the row; cycle_timer counts
 * the stepping calls. Table = the level variant's .cyc.bin (CYC1: name, our page, texture index, start1 / stop1 / speed1,
 * start2 / stop2 / speed2). Driver 1 equivalents: frame counter 0x800970D8 (paused: it stands still), page loaded =
 * tpageslots 0x800BE4F8 (16 slot bytes) holds the page, CLUT word 0x80087030[page * 32 + tex] (as texture_cluts).
 * A CLUT row another loaded texture shares is left alone (would cycle that one too; logged once).
 * Host-only (M8: guest table + StoreImage / LoadImage of the 16-entry rows per frame, like D2). CHI_C147_CYCLE=0: off. */
static int vram_put(int x, int y, int w, int h, const uint16_t* px);
/* C746 (Infrastructure #277, 29.11., user probe 67 Las Vegas night: 'flashing tiles' at the palace casino (151844-151851), wrong
 * shop windows (152200-152202), the Yahoo! banner's colours flipping (151149 / 151150)): C147's table holds each cycling
 * texture's (page, index) from the converted TEXINFO, but texrepack packs area pages PER AREA (CHI_PER_AREA, polish_pages: 'a
 * page index holds different textures in different areas'), so that position is right only in the areas TEXINFO was named
 * from. Las Vegas night (var_m62): DTSYN01 / 02, F-MTSYN2, SYN-CAS1, SYNSLOT are right in areas 6 / 8 only; elsewhere C147
 * rotated the CLUT of another texture every other frame (area 1: C7B, EXC03, HOTBOT1, NUGSHOP2, MCBAYSN; area 0: CHURCH3 / 5,
 * TRUK2, L-HSE07, L-WALL01 ...: palettes matched against the Driver 2 LEV, devtest/infra277/tools/cycvictims.py), and the
 * real neon there did not cycle. Driver 2 (REDRIVER2 objanim.c InitCyclingPals / ColourCycle) cycles the row of the NAMED
 * texture (texture_cluts[page][number] after GetTextureDetails). CHI_C746=1 (runtime, default OFF; needs the package's
 * colcycle_*.c746 = CYP1: name, the 6 cycle words, Driver 2's 16-entry palette): at phase 0 (level start / after every area
 * load / when a row changed under us) every CLUT row of the loaded pages (slot table 0x800BE4F8, CLUT words 0x80087030) is
 * compared with each name's Driver 2 palette; only rows holding exactly that palette (or our own last rotation of it) cycle,
 * up to 4 copies per name. Same rotation rule / timing as C147 (D2's). Host-only (M8: the same 32-byte compare in guest code
 * after the area load, as StoreImage + compare). */
static uint8_t s_c746_nm[16];                            /* found rows per name (reset at every level / variant change) */
static int c746_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C746"); v = e && *e == '1'; } return v; }
static int c746_cycle(int t, uint32_t fc, uint32_t steps, int* phase, uint32_t* timer) {
    const uint8_t* c = s_c746[t];
    uint32_t n = s_c746_n[t] >= 8u && !memcmp(c, "CYP1", 4) ? (uint32_t)c[4] | ((uint32_t)c[5] << 8) : 0u;
    if (n > 16u || 8u + 60u * n > s_c746_n[t]) n = 0;
    if (!n) return 0;
    static uint16_t cw[16][4], buf[16][4][16];
    uint8_t* nm = s_c746_nm;
    static uint32_t found_log, lost_log;
    for (uint32_t k = 0; k < steps; k++) {
        uint32_t frame = fc - steps + 1u + k;
        if (frame & 1u) continue;
        if (*phase == 0) {
            uint8_t slots[16];
            for (uint32_t s = 0; s < 16u; s++) slots[s] = psx_mod_read_byte(0x800BE4F8u + s);
            uint16_t seen[512]; uint32_t ns = 0;
            for (uint32_t i = 0; i < n; i++) {                /* keep rows that still hold our last rotation */
                uint32_t keep = 0;
                for (uint32_t m = 0; m < nm[i] && m < 4u; m++) {
                    int same = cw[i][m] != 0;
                    for (int j = 0; j < 16 && same; j++) if (gpu_vram_peek(((cw[i][m] & 63u) << 4) + j, cw[i][m] >> 6) != buf[i][m][j]) same = 0;
                    if (same) { cw[i][keep] = cw[i][m]; memcpy(buf[i][keep], buf[i][m], 32); keep++; }
                }
                nm[i] = (uint8_t)keep;
            }
            for (uint32_t s = 0; s < 16u; s++) {
                uint32_t page = slots[s];
                if (page >= 128u) continue;
                for (uint32_t x = 0; x < 32u; x++) {
                    uint16_t w = psx_mod_read_half(0x80087030u + 2u * (page * 32u + x));
                    int cx = (w & 63u) << 4, cy = w >> 6;
                    if (!w || cx + 16 > 1024 || cy >= 512) continue;
                    int dup = 0;
                    for (uint32_t q = 0; q < ns && !dup; q++) dup = seen[q] == w;
                    if (dup || ns >= 512u) continue;
                    seen[ns++] = w;
                    uint16_t row[16];
                    for (int j = 0; j < 16; j++) row[j] = gpu_vram_peek(cx + j, cy);
                    for (uint32_t i = 0; i < n; i++) {
                        const uint8_t* e = c + 8u + 60u * i;
                        if (memcmp(row, e + 28, 32) != 0) continue;
                        int have = 0;
                        for (uint32_t m = 0; m < nm[i]; m++) have |= cw[i][m] == w;
                        if (!have && nm[i] < 4u) { cw[i][nm[i]] = w; memcpy(buf[i][nm[i]], row, 32); nm[i]++; }
                        if (found_log < 64u) { found_log++; fprintf(stdout, "driver.chicago: C746 cycle %.12s -> CLUT %04X (page %u tex %u, area %u)\n", (const char*)e, w, (unsigned)page, (unsigned)x, (unsigned)psx_mod_read_word(0x800972C0u)); }
                    }
                }
            }
            *phase = 1;
            continue;
        }
        int reread = 0;
        for (uint32_t i = 0; i < n; i++) {
            const uint8_t* e = c + 8u + 60u * i;
            int16_t par[8]; memcpy(par, e + 12, 16);
            for (uint32_t m = 0; m < nm[i]; m++) {
                int same = 1;                                /* the row must still be ours (C381's rule) */
                for (int j = 0; j < 16 && same; j++) if (gpu_vram_peek(((cw[i][m] & 63u) << 4) + j, cw[i][m] >> 6) != buf[i][m][j]) same = 0;
                if (!same) {
                    if (lost_log < 16u) { lost_log++; fprintf(stdout, "driver.chicago: C746 cycle %.12s CLUT %04X replaced (area load): re-read\n", (const char*)e, cw[i][m]); }
                    reread = 1; continue;
                }
                for (int r = 0; r < 2; r++) {
                    int start = par[2 + 3 * r], stop = par[3 + 3 * r], speed = par[4 + 3 * r];
                    if (start < 0 || stop > 15 || start >= stop || (*timer & (uint32_t)speed) != 0u) continue;
                    uint16_t tmp = buf[i][m][start];
                    memmove(&buf[i][m][start], &buf[i][m][start + 1], (size_t)(stop - start) * 2u);
                    buf[i][m][stop] = tmp;
                }
                vram_put((cw[i][m] & 63u) << 4, cw[i][m] >> 6, 16, 1, buf[i][m]);
            }
        }
        (*timer)++;
        if (reread) *phase = 0;
    }
    return 1;
}
static void colour_cycle_vblank(int chi) {
    static int en = -1;
    if (en < 0) { const char* e = getenv("CHI_C147_CYCLE"); en = !(e && *e == '0'); }
    static uint32_t last_fc, timer, logged;
    static int phase, cur_t = -1;
    static uint16_t buf[24][16];
    static uint16_t clut[24];
    /* C381 (Infrastructure #123, Las Vegas: screen-sized blue / dark-red blocks over the facades): phase 0 cached each cycling
     * texture's CLUT position (0x80087030[page * 32 + tex]) and later frames wrote the rotated row there for good. An area
     * switch moves area pages between slots (CLUT row base per slot 0x800BE1BC; Vegas' start sits on the area 6 / 8 border:
     * the bad run switched 6 -> 8 -> 6 -> 8) and AREA_LOADING_FLAG is not always up at a vblank, so the cached position became
     * another texture's CLUT (the facades' rows 508 / 509) and the neon palette was written over it: flat neon-coloured
     * building fronts until the next area load. CHI_C381 (default ON since #123's window, =0 off): before each write the texture's CLUT word must still be the cached
     * one and the VRAM row must still hold what was written last; otherwise nothing is written and the rows are read again. */
    static int c381_on = -1, reread; static uint32_t c381_log;
    if (c381_on < 0) { const char* e2 = getenv("CHI_C381"); c381_on = !(e2 && *e2 == '0'); }   /* default ON since #123's window */
    int t = (s_chi_night ? 1 : 0) + (s_lvl_xd ? 2 : 0);
    int in_level = s_lvl_seen && s_vbl_n - s_lvl_beat <= LVL_BEAT_MAX;
    const uint8_t* c = s_cyc[t];
    uint32_t n = s_cyc_n[t] >= 8u && !memcmp(c, "CYC1", 4) ? (uint32_t)c[4] | ((uint32_t)c[5] << 8) : 0u;
    if (n > 24u || 8u + 28u * n > s_cyc_n[t]) n = 0;
    int c746 = c746_on() && s_c746_n[t] >= 8u && !memcmp(s_c746[t], "CYP1", 4);   /* C746 (#277): the palette table replaces CYC1 */
    if (c746) n = s_c746[t][4];
    {   /* C508 (Infrastructure #177, 18.11., user probe 54 snaps 37-40: Las Vegas Fremont neon flashing by day, day and night
         * differ): Driver 2 cycles its neon CLUTs only at night (REDRIVER2 objanim.c InitCyclingPals: 'only enabled at Night',
         * gTimeOfDay != TIME_NIGHT -> num_cycle_obj = 0); our day tables cycled too. CHI_C508 (runtime, default OFF; =1 on):
         * no cycling in the day variants (the neon keeps the level's own CLUT = Driver 2's day look). */
        static int c508 = -1;
        if (c508 < 0) { const char* e5 = getenv("CHI_C508"); c508 = e5 && *e5 == '1'; }
        if (c508 && !(t & 1)) n = 0;
    }
    uint32_t fc = psx_mod_read_word(0x800970D8u);
    if (!en || !chi || !in_level || !n || t != cur_t) { phase = 0; timer = 0; cur_t = t; last_fc = fc; memset(s_c746_nm, 0, sizeof s_c746_nm); return; }
    if (fc == last_fc) return;                               /* no new game frame (paused, menu) */
    uint32_t steps = fc - last_fc; last_fc = fc;
    if (steps > 4u) steps = 1u;
    if (psx_mod_read_word(AREA_LOADING_FLAG)) { phase = 0; return; }
    if (c746 && c746_cycle(t, fc, steps, &phase, &timer)) return;
    uint8_t slots[16];
    for (uint32_t s = 0; s < 16u; s++) slots[s] = psx_mod_read_byte(0x800BE4F8u + s);
    for (uint32_t k = 0; k < steps; k++) {
        uint32_t frame = fc - steps + 1u + k;
        if (frame & 1u) continue;
        for (uint32_t i = 0; i < n; i++) {
            const uint8_t* e = c + 8u + 28u * i;
            int16_t par[8]; memcpy(par, e + 12, 16);
            uint32_t page = (uint16_t)par[0], tex = (uint16_t)par[1];
            if (page >= 128u || tex >= 32u) continue;
            int loaded = 0;
            for (uint32_t s = 0; s < 16u; s++) if (slots[s] == page) loaded = 1;
            if (!loaded) continue;
            if (phase == 0) {
                uint16_t cw = psx_mod_read_half(0x80087030u + 2u * (page * 32u + tex));
                clut[i] = 0;
                int cx = (cw & 63u) << 4, cy = cw >> 6;
                if (!cw || cx + 16 > 1024 || cy >= 512) continue;
                int shared = 0;                               /* another loaded texture with this CLUT row? */
                for (uint32_t s = 0; s < 16u && !shared; s++) {
                    if (slots[s] == 0xFFu || slots[s] >= 128u) continue;
                    for (uint32_t x = 0; x < 32u; x++)
                        if ((slots[s] != page || x != tex) && psx_mod_read_half(0x80087030u + 2u * (slots[s] * 32u + x)) == cw) { shared = 1; break; }
                }
                if (shared) {
                    if (!(logged & (1u << i))) { logged |= 1u << i; fprintf(stdout, "driver.chicago: C147 cycle: %.12s CLUT %04X shared, not cycled\n", (const char*)e, cw); }
                    continue;
                }
                clut[i] = cw;
                for (int j = 0; j < 16; j++) buf[i][j] = gpu_vram_peek(cx + j, cy);
                continue;
            }
            if (!clut[i]) continue;
            if (c381_on) {                                    /* C381 (#123): the row must still be ours (see above) */
                uint16_t cw = psx_mod_read_half(0x80087030u + 2u * (page * 32u + tex));
                int same = cw == clut[i];
                for (int j = 0; j < 16 && same; j++) if (gpu_vram_peek(((clut[i] & 63u) << 4) + j, clut[i] >> 6) != buf[i][j]) same = 0;
                if (!same) {
                    if (c381_log < 8u) { c381_log++; fprintf(stdout, "driver.chicago: C381 cycle: %.12s CLUT %04X -> %04X / row replaced (area pages moved): re-read, not written\n", (const char*)e, clut[i], cw); }
                    clut[i] = 0; reread = 1;
                    continue;
                }
            }
            for (int r = 0; r < 2; r++) {
                int start = par[2 + 3 * r], stop = par[3 + 3 * r], speed = par[4 + 3 * r];
                if (start < 0 || stop > 15 || start >= stop || (timer & (uint32_t)speed) != 0u) continue;
                uint16_t tmp = buf[i][start];
                memmove(&buf[i][start], &buf[i][start + 1], (size_t)(stop - start) * 2u);
                buf[i][stop] = tmp;
            }
            vram_put((clut[i] & 63u) << 4, clut[i] >> 6, 16, 1, buf[i]);
        }
        if (phase) timer++;
        else phase = 1;
        if (reread) { phase = 0; reread = 0; }               /* C381: read the rows again on the next cycle frame */
    }
}

void d1pack_sound_vblank(void);                          /* C177 (sound section) */
static void glow_offsets_vblank(void) {
    test_oc_vblank();
    d1pack_sound_vblank();
    test_pose_vblank();
    start_heading_vblank();
    d1pack_cos_vblank();                                 /* C177 */
    int chi = chicago_active();
    night_look_vblank(chi);
    c301_vblank(chi);                                    /* C301 (#97) */
    clear_bg_vblank(chi);
    colour_cycle_vblank(chi);
    (void)s_c38_words;   /* C38: static exe patch now (exe_patches look_city_patches); no RAM rewrite */
    c45_vblank(chi);
    /* C45 part 3: the guest page loop (exe patch group CHI_C45_SKIP) reads the stable-page end from main RAM
     * (gp+0x2174, unused by the exe); 0 = no skipping, so every original city loads as before. Host-only
     * provisioning for now (M8: the PS1 path would carry it in the level or the exe). */
    {
        uint32_t want = chi ? s_stable_end : 0u;
        if (psx_mod_read_word(0x800988E4u) != want) psx_mod_write_word(0x800988E4u, want);
    }
    minimap_vblank(chi);
    cbx_vblank(chi);
    cam_vblank(chi);                                     /* C163 */
    c691_vblank();                                       /* #238 C691 GTA VIEW: culling words + object planes (CHI_C691) */
    twst_vblank(chi);                                    /* C164 / C165 */
    /* C149 (exe c149: the player's tyre-track wheel row = SKC 0x800937A4; zero block, cleared at boot, so no image value): the
     * player's own cosmetics row 0 (C42M layout) while a Driver 2 city runs, else row 1 as Driver 1. Written only once the exe
     * data is in RAM (a write during boot made the runtime's expected-byte guard reject the mod plan, 22:28 build-wip). */
    if (psx_mod_read_word(MAP_ENTRY3 + 8u) != 0u) {
        uint32_t want = ((chi && d2_city() >= 0) || c210_d1_twin()) ? 0x800A0E20u : 0x800A0E84u;   /* C210 audit: + a twin in a D1 map */
        {   /* C606 (#199, CHI_C606): a taken car (C204 1b, car 0 = model m) leaves its tyre tracks / burnout smoke at ITS wheel
             * points (row m, as the k_take light / exhaust words), not the own car's row 0 (Driver 2: car_cosmetics[model]) */
            static int c606 = -1;
            if (c606 < 0) { const char* e = getenv("CHI_C606"); c606 = e && *e == '1'; }
            int pm = c606 ? chi_c204_player_model() : 0;
            if (pm > 0 && pm < 8) want = 0x800A0E20u + 100u * (uint32_t)pm;
        }
        if (psx_mod_read_word(0x800937A4u) != want) psx_mod_write_word(0x800937A4u, want);
    }
    {   /* C12 zoom (16.10.): MAP_CLUT_EXTRA (0x800978A4 = gp+0x1134, exe_patches MAP_CLUT) moves the map CLUT read
         * behind a Driver 2 map's larger tile table (polish_map CLUT_AT = 2 x tiles + 8, word aligned, when the
         * map has more than D1's 160 tile slots); 0 = map + 0x148 as in every D1 city */
        uint32_t tiles = s_have_map ? (s_chi_map[4] & 0xFFu) : 0u;
        uint32_t extra = (chi && tiles > 160u) ? (((2u * tiles + 8u + 3u) & ~3u) - 0x148u) : 0u;
        if (psx_mod_read_word(0x800978A4u) != extra) psx_mod_write_word(0x800978A4u, extra);
    }
    /* C37 (16.10.): D2_PLANES (0x80097880 = gp+0x1110, exe_patches slope_div): -1 = MapHeight / FindSurfaceD2 divide
     * the plane by b (Driver 2's sdHeightOnPlane, exact slopes), 0 = Driver 1's >> 12 (bit-identical) */
    if (psx_mod_read_word(0x80097880u) != (chi ? 0xFFFFFFFFu : 0u)) psx_mod_write_word(0x80097880u, chi ? 0xFFFFFFFFu : 0u);
    /* C45 quay (16.10.): NEAR_SUB (0x80097894 = gp+0x1124, exe_patches NEAR_SUB) = Driver 2's near-only
     * subdivision (big world quads leaving the guard band, big tiles reaching the camera); 0 in every D1 city */
    {   /* bit 0 = world quads, bit 1 = tiles; CHI_NEAR_SUB_BITS overrides the Driver 2 value (tests) */
        static int bits = -1;
        if (bits < 0) { const char* e = getenv("CHI_NEAR_SUB_BITS"); bits = e && *e ? atoi(e) & 3 : 3; }
        uint32_t want = chi ? (uint32_t)bits : 0u;
        if (psx_mod_read_word(0x80097894u) != want) psx_mod_write_word(0x80097894u, want);
        /* NEAR_PIECE (0x800978AC = gp+0x113C): sub-pieces with avg sz / 2 < 0x20 + this are dropped (D1: 0) */
        static int piece = -1;
        if (piece < 0) { const char* e = getenv("CHI_NEAR_PIECE"); piece = e && *e ? atoi(e) & 0x3FF : 96; }
        uint32_t pw = chi ? (uint32_t)piece : 0u;
        if (psx_mod_read_word(0x800978ACu) != pw) psx_mod_write_word(0x800978ACu, pw);
    }
    sky_vblank(chi);
    weather_vblank(chi);                                  /* C174 */
    switch_glow(!chi ? 1 : s_d2c[s_assets_city].glow);
    int chday = (other_level_active() && !(d2_virtual(s_virtual) && s_chi_night)) || la_day_active();
    /* C63: LA by day: LA's Take a Ride script sets the night flag (opcode 0x1F) in the parse; cleared here every
     * vblank (the parse runs before the level load, whose readers come after several CD-wait vblanks) */
    if (la_day_active() && s_wx_run != WX_DAWN && s_wx_run != WX_DUSK     /* C174: dawn / dusk run with Driver 1's night flag */
        && psx_mod_read_word(NIGHT_FLAG) != 0u) psx_mod_write_word(NIGHT_FLAG, 0u);
    /* C47 (14.10.): with the static exe patch (exe_patches look_city_patches) the CITY == 3 sites read
     * LOOK_CITY (0x8009789C: CITY, or 0x7F for Chicago by day) and C3 (0x80097898: 3, or 0x7F) from main
     * RAM; no code word is rewritten, so those functions stay native. Without it (older exe) the code
     * words are switched as before. */
    uint32_t look = chday ? 0x7Fu : psx_mod_read_word(CITY_WORD), c3 = chday ? 0x7Fu : 3u;
    if (psx_mod_read_word(0x8009789Cu) != look) psx_mod_write_word(0x8009789Cu, look);
    if (psx_mod_read_word(0x80097898u) != c3) psx_mod_write_word(0x80097898u, c3);
    /* C63 (Design 18.10.): LA by day: the far-street flat quads take the plane word 0x80097150 and the fog word
     * 0x80097138 (set once per level by 0x800298BC, read by 0x800270D4; 0x00BBGGRR); they held LA's night values.
     * Day: plane (112, 111, 105), fog (226, 212, 190). LA night and the D1 cities keep the exe's values. */
    if (la_day_active()) {
        if (psx_mod_read_word(0x80097150u) != 0x00696F70u) psx_mod_write_word(0x80097150u, 0x00696F70u);
        if (psx_mod_read_word(0x80097138u) != 0x00BED4E2u) psx_mod_write_word(0x80097138u, 0x00BED4E2u);
    }
    /* C55 (16.10.): SUN_CITY (0x80097884, exe sky-sun test 0x8004702C) = LOOK_CITY, except Chicago: 0x7F by day,
     * 0x7E by night (the moon disc is drawn, its glare skipped by the exe stub 0x80011868) */
    {
        uint32_t sun = chicago_active() ? (s_chi_night ? 0x7Eu : 0x7Fu) : look;
        if (psx_mod_read_word(0x80097884u) != sun) psx_mod_write_word(0x80097884u, sun);
    }
    /* C51: CARSET_CITY (0x800978A0) picks the damage zone tables (exe patch at 0x8003E5A8): the city whose
     * car set the loaded Chicago level carries (Miami's by day), else CITY */
    uint32_t cs = chicago_active() ? (s_chi_night ? (s_carsets >> 8) & 0xFFu : s_carsets & 0xFFu)
                                   : psx_mod_read_word(CITY_WORD);
    if (psx_mod_read_word(0x800978A0u) != cs) psx_mod_write_word(0x800978A0u, cs);
    /* C17: DROWN_RANGE (0x800978A8, exe_patches DROWN_EDGE): a car with a wheel on sea ground whose y lies in
     * [-1120, -1120 + range) drowns even if its centre cell is not water; Driver 2 cities only (0 = D1 rule) */
    /* M3: the band [-(water + 36), -(water + 36) + range) must stay below the street: Chicago's deep water (1084) keeps 620,
     * Havana's shallow harbour (160) gets range = band start, i.e. up to y 0 */
    uint32_t dr = chi && !c236_active() ? (uint32_t)(-s_sea_y + 36 < 620 ? -s_sea_y + 36 : 620) : 0u;   /* C236: no DROWN_EDGE */
    if (psx_mod_read_word(0x800978A8u) != dr) psx_mod_write_word(0x800978A8u, dr);
    /* M3: BANDW 0x80093624 (exe_patches C17 band cave) = the band start: 36 under the city's water (Chicago 1120,
     * Havana 2786); 0 in the D1 cities (DROWN_RANGE 0 there anyway) */
    {
        uint32_t band = chi ? (uint32_t)(-s_sea_y + 36) : 0u;
        if (psx_mod_read_word(0x80093624u) != band) psx_mod_write_word(0x80093624u, band);
    }
    /* C66 (17.10.): NEARCULL (0x80093390, exe_patches c66_patches): car polygons whose RTPT saturated (vertex behind / at
     * the camera) are rejected in Chicago; 0 = Driver 1's drawing (garbled near polygons) in the D1 cities */
    {
        uint32_t nc = chi ? 0x80000000u : 0u;
        if (psx_mod_read_word(0x80093390u) != nc) psx_mod_write_word(0x80093390u, nc);
    }
    /* Chicago night moon (Design SKY_SPRITES, 14.10.): D1's sun/flare routine draws SKYSUN at the day vector
     * 0x80096C24 (x, y, z halfwords) at night too; Chicago night (whose LEV may carry D2's SKYMOON in the SKYSUN
     * slot, CHI_NIGHT_MOON) puts it where D2 puts its moon: (-32000, -11500, -18000). Everything else: D1's sun
     * (-32000, -11000, -5000). Host-only (M8: a per-city vector table or the night LEV). */
    {
        int moon = chicago_active() && s_chi_night;
        uint32_t w0 = moon ? ((uint32_t)(uint16_t)-32000 | ((uint32_t)(uint16_t)-11500 << 16))
                           : ((uint32_t)(uint16_t)-32000 | ((uint32_t)(uint16_t)-11000 << 16));
        uint32_t w1 = moon ? (uint32_t)(uint16_t)-18000 : (uint32_t)(uint16_t)-5000;
        if (psx_mod_read_word(0x80096C24u) != w0) psx_mod_write_word(0x80096C24u, w0);
        if ((psx_mod_read_word(0x80096C28u) & 0xFFFFu) != w1)
            psx_mod_write_word(0x80096C28u, (psx_mod_read_word(0x80096C28u) & 0xFFFF0000u) | w1);
    }
    {   /* R35 (exe_patches C35T): THRS 0x800933B8 = the player thrust scale (1/4096) in car set 4: the player choice's
         * cosmetics row (COS entry 0, +96) carries Driver 2's powerRatio x 4915 x 1.32 / 7200 (convert polish_cosmetics);
         * 0 elsewhere = Driver 1's thrust (Miami choice 3 keeps its 19/16) */
        uint32_t cs4 = psx_mod_read_word(0x800978A0u);
        int32_t v = (int32_t)(int16_t)psx_mod_read_half(0x800A0E20u + 96u);
        uint32_t want = (((cs4 == 4u && chicago_active()) || d1pack_now()) && v >= 1024 && v <= 8192 && v != 4096) ? (uint32_t)v : 0u;
        {   /* C291 (Infrastructure #84 09.11., user probe 45: 'start in a bus, get into another car: it keeps the bus's speed'):
             * the scale above is the player CHOICE's row (COS entry 0), also while car 0 drives a taken model m (C204 1b:
             * handling / wheels already follow row m, k_take 0x8001D724). Now the taken car's own row m (+96: its Driver 2
             * thrust, package CHI_C291 writes it into the traffic rows; the special's row carries it already), a row without
             * one = Driver 2's powerRatio 4096 in a Driver 2 city (3691, R35's formula) and Driver 1's thrust exactly (4096,
             * no Miami choice-3 bonus) elsewhere. Runtime CHI_C291 (default ON since #84 10.11., =0 off). Host-only (M8: the same
             * choice in the C35T cave from car 0 +2). */
            static int c291 = -1;
            if (c291 < 0) { const char* e = getenv("CHI_C291"); c291 = !(e && *e == '0'); }   /* default ON since #84 10.11. */
            int pm = chi_c204_player_model();
            if (c291 && pm >= 1 && pm <= 5) {
                int32_t vm = (int32_t)(int16_t)psx_mod_read_half(0x800A0E20u + 100u * (uint32_t)pm + 96u);
                want = vm >= 1024 && vm <= 8192 && vm != 4096 ? (uint32_t)vm : (cs4 == 4u && chicago_active()) ? 3691u : 4096u;
            }
        }
        s_u2_thrs_base = want;                          /* C268 #79: a Driver 2 chase's rubber band (u2_plugin.c) */
        want = u2_thrs_adjust(want);
        uint32_t spd2 = psx_mod_read_word(0x800933CCu) & 3u;   /* #191: bits 2-5 = other cheats */
        if (spd2) {                                     /* C88 SUPER SPEED (SPD2): thrust x 2 (drag is linear: top speed x 2) */
            uint32_t base = want ? want : ((psx_mod_read_word(0x8009683Cu) == 3u && psx_mod_read_word(0x80096834u) == 0u)
                                           ? 4864u : 4096u);   /* C35T's Miami choice-3 rule (19 / 16) */
            want = (spd2 == 2u ? 4u : 2u) * base;        /* C252 ULTRA SPEED (SPD2 2): 2 x SUPER SPEED */
        }
        if (psx_mod_read_word(0x800933B8u) != want) psx_mod_write_word(0x800933B8u, want);
    }
    /* C42 step 1 / r3 (b): car-set city 4 = Driver 2 traffic cars: their civ zone rows (resident models 1..3 or 1..5,
     * verts 300 B + polys 420 B per model) in a mod-memory block; entry 4 of the exe's civ verts / polys pointer tables
     * (0x8008A6EC / 0x8008A72C) points one row before it (row 0 = the player's, unused). The old place 0x800A0E20 holds
     * the six-model tables now (exe_patches c42m_patches). */
    {
        uint32_t nm = s_dmg_civ_n == 900u ? 5u : (s_dmg_civ_n == 540u ? 3u : 0u);
        if (cs == 4u && nm && !s_civ_block) s_civ_block = psx_mod_alloc_guest_memory(3600u, 16u);
        if (cs == 4u && nm && s_civ_block) {
            uint32_t pv = s_civ_block + 1500u;            /* polys rows after 5 verts rows */
            if (psx_mod_read_word(0x8008A6ECu) != s_civ_block - 300u) psx_mod_write_word(0x8008A6ECu, s_civ_block - 300u);
            if (psx_mod_read_word(0x8008A72Cu) != pv - 420u) psx_mod_write_word(0x8008A72Cu, pv - 420u);
            if (psx_mod_read_word(s_civ_block) != s_dmg_civ[0] || psx_mod_read_word(pv) != s_dmg_civ[75u * nm]) {
                for (uint32_t i = 0; i < 375u; i++) psx_mod_write_word(s_civ_block + 4u * i, i < 75u * nm ? s_dmg_civ[i] : 0xFFFFFFFFu);
                for (uint32_t i = 0; i < 525u; i++) psx_mod_write_word(pv + 4u * i, i < 105u * nm ? s_dmg_civ[75u * nm + i] : 0xFFFFFFFFu);
                fprintf(stdout, "driver.chicago: C42 Driver 2 civ zone rows (%u models) at 0x%08X\n", nm, s_civ_block);
            }
        }
    }
    /* C42 r3 (b) (exe_patches c42m_patches): six resident car models. PBUF / PCAP (0x800933A0 / A4): car set 4 builds its
     * models into a mod-memory polygon buffer (6 Driver 2 models ~ 900 entries; Driver 1's buffer has 666), 0 = Driver 1's
     * buffer and cap. SPAWN (16 bytes at 0x800932B8): the civilian model by rand & 15; Driver 1's {2, 3} x 8, car set 4
     * Driver 2's list (civ_ai.c modelRandomList: 4 x each civilian, one more each, 1 / 16 the special), models 4 / 5 only
     * while loaded (clean pointers 0x800A1AC0 / C4). Host-only parts (M8 list): the buffer size, the per-car-set choice. */
    {
        enum { PCAP_D2 = 1400u };
        if (cs == 4u && !s_pbuf) s_pbuf = psx_mod_alloc_guest_memory((PCAP_D2 + 2u + 240u) * 24u, 16u);   /* + group 5 (specials) */
        uint32_t pb = cs == 4u && s_pbuf ? s_pbuf : 0u, pc = pb ? PCAP_D2 : 0u;
        { uint32_t gp, gc; if (chi_c726n_pbuf(&gp, &gc)) { pb = gp; pc = gc; } }   /* #274 C726 NEIGH: the garage's 4-car buffer (else a vblank
                                                       * in the middle of the cave's build reset it: groups cut at 666) */
        if (psx_mod_read_word(0x800933A0u) != pb) psx_mod_write_word(0x800933A0u, pb);
        if (psx_mod_read_word(0x800933A4u) != pc) psx_mod_write_word(0x800933A4u, pc);
        s_spc_cs = cs;
        specials_vblank(cs, 0);
        sfx_vblank(cs);
        /* R32 (exe_patches c42p / c42l): civilian palettes PALT (16 bytes at 0x800932EC: Driver 1 1..4; car set 4 1..5 =
         * Driver 2's four colour variants + the base paint) and the cop lights: COPW (0x800933A8: y delta << 16 | z) and
         * the x table 0x8008A8D8 ("p`P@@P`p" in Driver 1; Chicago: Driver 2's fixed pair at the cop model's roof bar,
         * lump model 0: x +-50, y -120, z 46 vs Driver 1's -164 / 15) */
        int d2c = cs == 4u;
        {
            uint32_t cw = d2c ? (((uint32_t)(s_cop_y + 164) & 0xFFFFu) << 16) | (uint32_t)s_cop_z : 15u;   /* C162: measured */
            if (psx_mod_read_word(0x800933A8u) != cw) psx_mod_write_word(0x800933A8u, cw);
            /* C157b: the player's police pack -> COPF / COPP (both 0 otherwise = Driver 1) */
            int cop = pack_active() && psx_mod_read_word(0x8009683Cu) == 0u && (pack_is_police() || pack_is_siren_special());   /* + C575 (#191) */
            uint32_t cf = cop ? 1u : 0u, cp = cop ? s_ply_bar : 0u;
            if (psx_mod_read_word(0x800932C8u) == 0x8F87CC30u) {   /* only once the exe + mod plan are in RAM */
                if (psx_mod_read_word(0x800937DCu) != cf) psx_mod_write_word(0x800937DCu, cf);
                if (psx_mod_read_word(0x800937E0u) != cp) psx_mod_write_word(0x800937E0u, cp);
            }
        }
        /* C211 #40: not while a C208 pick waits in SPAWN / PALT for the picker's spawn (this vblank landed between the picker
         * hook and the spawn's table reads at another game-frame point in a Quick Replay -> other model / paint) */
        int c208p = c208_pending();
        if (psx_mod_read_word(0x800932C8u) == 0x8F87CC30u) {
            static const uint8_t pal_d1[4] = { 1, 2, 3, 4 };
            for (int i = 0; i < 4 && !c208p; i++) {
                uint32_t w = 0;
                for (int k = 0; k < 4; k++) w |= (uint32_t)(d2c ? (uint8_t)(1 + (4 * i + k) % 5) : pal_d1[k]) << (8 * k);
                if (psx_mod_read_word(0x800932ECu + 4u * (uint32_t)i) != w) psx_mod_write_word(0x800932ECu + 4u * (uint32_t)i, w);
            }
            uint32_t xb = (uint32_t)(s_cop_x & 0xFF) * 0x01010101u;   /* C162: Havana / Rio cops' narrow top (Driver 2: one centre light) */
            uint32_t x0 = d2c ? xb : 0x40506070u, x1 = d2c ? xb : 0x70605040u;   /* "p`P@" "@P`p" */
            /* C747 (Infrastructure #277, 29.11., user probe 67 snapshot 152028: 'the Las Vegas police cars' siren lights sit too
             * close to the centre, check Driver 2'): Driver 2's Las Vegas bar (REDRIVER2 cosmetic.c AddCopCarLight, GameLevel 2)
             * puts each light at x = cog.vx + (xpos1[pos] + policeLight.vx) * sign, xpos1 = {48, 32, 16, 0, 0, 16, 32, 48}
             * cycling on odd frames = Driver 1's FUN_80046000 loop over its table 0x8008A8D8, whose bytes C162 had set to the
             * measured roof half-width (<= 50) at every step: a still pair at +-50. The Vegas cop (LCF model 3) has policeLight
             * (34, 0, 0) and cog.vx 0 (all four Driver 2 cities' cops: vx 34) -> x (34 + xpos1) x 1.32 (the Driver 2 car scale)
             * = 108, 87, 66, 45, 45, 66, 87, 108: two moving bars from 45 to 108 out, as in Driver 2. y / z stay C162's (on
             * the roof). CHI_C747=1 (runtime, default OFF); other cities unchanged (Chicago: its fixed pos-3 pair; Havana / Rio:
             * centre). PS1-native: 8 RAM bytes written per level (M8: the level-load code writes them). */
            static int c747 = -1;
            if (c747 < 0) { const char* e7 = getenv("CHI_C747"); c747 = e7 && *e7 == '1'; }
            s_c747_live = c747 && d2c && d2_city() == 2;
            if (s_c747_live) { x0 = 0x2D42576Cu; x1 = 0x6C57422Du; }   /* 108 87 66 45 | 45 66 87 108 */
            if (!s_c504_d1) {                                   /* C504 (#176): not while the player's Driver 1 bar table is live */
                if (psx_mod_read_word(0x8008A8D8u) != x0) psx_mod_write_word(0x8008A8D8u, x0);
                if (psx_mod_read_word(0x8008A8DCu) != x1) psx_mod_write_word(0x8008A8DCu, x1);
            }
        }
        /* only once the mod plan is in RAM (PCAVE's first word there): the plan's expected-byte guard at the exe entry
         * would reject the whole plan (boot unmodified) if this text page already held the plugin's bytes */
        if (!c208p) spawn_table_write(cs);
    }
    /* C42E (17.10., exe_patches c42e_patches): player zone rows at CAR_TABLES_ADDR (entry 4 of the player tables):
     * Driver 2 player cars' rows, or Driver 1's (copied from DTL, the entry-0 tables) for a car set 4 level with
     * Driver 1 player cars; DentCar's player rule and the player's collision box by main-RAM words (0 = Driver 1) */
    {
        int d1p = d1pack_now();                          /* C177: a pack in a Driver 1 city */
        uint32_t dmn = 0; const uint8_t* dm = d1p ? pack_chunk("DMGR", &dmn) : NULL;
        if (dm && dmn != 4u + 4u * 180u) dm = NULL;
        if ((cs == 4u || d1p) && !s_car_tables) {
            s_car_tables = psx_mod_alloc_guest_memory(CAR_TABLES_BYTES, 16u);
            fprintf(stdout, "driver.chicago: C42E car tables at 0x%08X\n", s_car_tables);
        }
        const uint32_t CAR_TABLES_ADDR = s_car_tables;
        int d2p = cs == 4u && s_dmg_ply_n == 720u && s_car_tables;
        if (cs == 4u && s_car_tables) {
            /* entry 4 (car set 4) of the player verts / polys pointer tables -> this block */
            if (psx_mod_read_word(0x8008A6CCu) != CAR_TABLES_ADDR) psx_mod_write_word(0x8008A6CCu, CAR_TABLES_ADDR);
            if (psx_mod_read_word(0x8008A70Cu) != CAR_TABLES_ADDR + 1200u) psx_mod_write_word(0x8008A70Cu, CAR_TABLES_ADDR + 1200u);
            if (d2p) {
                static uint32_t dmg_gen = 0xFFFFFFFFu;    /* C166 sweep: a new pack rewrites even with equal sample words */
                if (dmg_gen != s_pack_gen || psx_mod_read_word(CAR_TABLES_ADDR) != s_dmg_ply[0] || psx_mod_read_word(CAR_TABLES_ADDR + 1200u) != s_dmg_ply[300]) {
                    dmg_gen = s_pack_gen;
                    for (uint32_t i = 0; i < 720u; i++) psx_mod_write_word(CAR_TABLES_ADDR + 4u * i, s_dmg_ply[i]);
                    fprintf(stdout, "driver.chicago: C42E Driver 2 player damage rows written to 0x%08X\n", CAR_TABLES_ADDR);
                }
            } else {
                uint32_t sv = psx_mod_read_word(0x8008A6BCu) | 0x80000000u, sp = psx_mod_read_word(0x8008A6FCu) | 0x80000000u;
                if (sv != 0x80000000u && psx_mod_read_word(sv) != 0u
                    && (psx_mod_read_word(CAR_TABLES_ADDR) != psx_mod_read_word(sv)
                        || psx_mod_read_word(CAR_TABLES_ADDR + 1200u) != psx_mod_read_word(sp))) {
                    for (uint32_t i = 0; i < 300u; i++) psx_mod_write_word(CAR_TABLES_ADDR + 4u * i, psx_mod_read_word(sv + 4u * i));
                    for (uint32_t i = 0; i < 420u; i++) psx_mod_write_word(CAR_TABLES_ADDR + 1200u + 4u * i, psx_mod_read_word(sp + 4u * i));
                }
            }
        }
        {   /* C177: the city's (car set = CITY) player verts / polys pointer entries -> the pack's DMGR rows while a pack drives
             * in a Driver 1 city; Driver 1's pointers back as soon as it does not (classic Driver 1 bit-exact) */
            static uint32_t d1_saved[2], d1_cs = 0xFFFFFFFFu, d1_gen = 0xFFFFFFFFu;
            if (d1p && dm && s_car_tables && cs < 8u) {
                uint32_t ev = 0x8008A6BCu + 4u * cs, ep = 0x8008A6FCu + 4u * cs;
                if (d1_cs != cs) {
                    if (d1_cs != 0xFFFFFFFFu) { psx_mod_write_word(0x8008A6BCu + 4u * d1_cs, d1_saved[0]); psx_mod_write_word(0x8008A6FCu + 4u * d1_cs, d1_saved[1]); }
                    d1_saved[0] = psx_mod_read_word(ev); d1_saved[1] = psx_mod_read_word(ep); d1_cs = cs; d1_gen = 0xFFFFFFFFu;
                }
                if (d1_gen != s_pack_gen) {
                    for (uint32_t i = 0; i < 75u; i++) psx_mod_write_word(CAR_TABLES_ADDR + 4u * i, (uint32_t)le32(dm + 4u + 4u * i));
                    for (uint32_t i = 0; i < 105u; i++) psx_mod_write_word(CAR_TABLES_ADDR + 1200u + 4u * i, (uint32_t)le32(dm + 4u + 300u + 4u * i));
                    d1_gen = s_pack_gen;
                    fprintf(stdout, "driver.chicago: C177 pack damage rows (car set %u) at 0x%08X\n", (unsigned)cs, CAR_TABLES_ADDR);
                }
                if (psx_mod_read_word(ev) != CAR_TABLES_ADDR) psx_mod_write_word(ev, CAR_TABLES_ADDR);
                if (psx_mod_read_word(ep) != CAR_TABLES_ADDR + 1200u) psx_mod_write_word(ep, CAR_TABLES_ADDR + 1200u);
            } else if (d1_cs != 0xFFFFFFFFu) {
                psx_mod_write_word(0x8008A6BCu + 4u * d1_cs, d1_saved[0]); psx_mod_write_word(0x8008A6FCu + 4u * d1_cs, d1_saved[1]);
                d1_cs = 0xFFFFFFFFu;
            }
        }
        uint32_t w[4] = { 0 };                         /* PDMG PBX PBZ PBS (exe_patches C42E_GP: 0x80093380..8C) */
        /* C42 r3 (exe_patches c42d_patches): Driver 2's DentCar rule with its per-polygon damage kinds: a 2 KB block in mod
         * memory = AI rows by resident model (row 0 unused) + player rows by choice; RULEB 1, LTABC / LTABP its rows */
        uint32_t nai = s_dmg_lvl_n == 2304u ? 5u : (s_dmg_lvl_n == 1792u ? 3u : 0u);   /* AI rows (models 1..nai) */
        int ruleb = d2p && nai;
        static uint32_t lvl_choice = 0xFFFFFFFFu;
        if (ruleb && !s_lvl_block) s_lvl_block = psx_mod_alloc_guest_memory(1536u, 16u);
        uint32_t ch = psx_mod_read_word(0x8009683Cu) & 3u;
        uint32_t chg = ch | s_pack_gen << 8;           /* C157: a new pack rewrites the rows of the same choice */
        if (c790_rows()) chg ^= (s_c790_gen & 0x7Fu) << 24;   /* C790: ... and a city's assets load too */
        if (ruleb && s_lvl_block && lvl_choice != chg) {     /* row 0 = the player's choice, rows 1..5 = AI models 1..5; (L ^ 1) */
            for (uint32_t i = 0; i < 1536u; i += 4u) {
                uint32_t v = 0;
                for (uint32_t k = 0; k < 4u; k++) {
                    uint32_t at = i + k, row = at >> 8, col = at & 255u;
                    uint32_t src = row == 0u ? (256u * (nai + ch) + col) : (row <= nai ? 256u * (row - 1u) + col : 0xFFFFFFFFu);
                    v |= (uint32_t)(src < s_dmg_lvl_n ? s_dmg_lvl[src] & 3u : 3u) << (8u * k);   /* R33: final L ^ 1 (convert) */
                }
                psx_mod_write_word(s_lvl_block + i, v);
            }
            lvl_choice = chg;
            if (s_spc_cur) spd_write_row5(s_lvl_block, s_chi_night ? 1 : 0, s_spc_cur);   /* Q45 B: keep the special's row */
        }
        ruleb = ruleb && s_lvl_block;
        /* C177 / C176 (Infrastructure #8): a Driver 2 pack in a Driver 1 city = Driver 2's DentCar rule for the player only:
         * row 0 = the pack's LVLR, RULEB 0 (AI cars: Driver 1's cap 1 / shift 7 through the new DCAVE1), PDMG 1 (cap 2).
         * Only with the new DCAVE1 in RAM (word 4 = lw at, RULEB): the old one would send the AI cars to their rows too. */
        /* C192 (Polish audit 02.11.): a Driver 1 AI-model pack picked as the player (packs_7, CHI_POLISH_D1AIRULE: DMGR rule word
         * 2 + twinned textures) takes the same rule (Driver 2's: clean at level 1, the +128 twin at level 2); Driver 1's player
         * rule (+64 per level) showed neighbour textures on them. CHI_C192=0: Driver 2 packs only (as before). */
        static int c192 = -1;
        if (c192 < 0) { const char* e = getenv("CHI_C192"); c192 = !(e && e[0] == '0'); }
        uint32_t lvn = 0; const uint8_t* lv = (d1p && dm && le32(dm) == 2 && (c192 || pack_game() == 2)) ? pack_chunk("LVLR", &lvn) : NULL;
        int d1rule = !ruleb && lv && lvn == 256u && psx_mod_read_word(0x80011BC8u) == 0x8F81CC28u;
        if (d1rule && !s_lvl_block) s_lvl_block = psx_mod_alloc_guest_memory(1536u, 16u);
        d1rule = d1rule && s_lvl_block;
        if (d1rule) {
            static uint32_t d1l_gen = 0xFFFFFFFFu;
            if (d1l_gen != s_pack_gen || lvl_choice != 0xFFFFFFFEu) {
                for (uint32_t i = 0; i < 1536u; i += 4u) {
                    uint32_t v = 0;
                    for (uint32_t k = 0; k < 4u; k++) v |= (uint32_t)(i + k < 256u ? lv[i + k] & 3u : 3u) << (8u * k);
                    psx_mod_write_word(s_lvl_block + i, v);
                }
                d1l_gen = s_pack_gen; lvl_choice = 0xFFFFFFFEu;   /* the Driver 2 city path rewrites its rows next time */
                fprintf(stdout, "driver.chicago: C177 Driver 2 damage rule for the pack (player row) at 0x%08X\n", s_lvl_block);
            }
        }
        {
            uint32_t rw[2] = { ruleb ? 1u : 0u, ruleb || d1rule ? s_lvl_block : 0u };
            static const uint32_t ra[2] = { 0x80093398u, 0x8009339Cu };
            for (int i = 0; i < 2; i++)
                if (psx_mod_read_word(ra[i]) != rw[i]) psx_mod_write_word(ra[i], rw[i]);
        }
        if (d2p || (d1p && dm)) {
            w[0] = d2p ? (ruleb ? 1u : 2u)             /* player: clamp 3 ^ 1 = 2 (D2 rule) / 3 ^ 2 = 1, shift 7 (+128) */
                       : d1rule ? 1u                   /* C176: Driver 2's rule for a Driver 2 pack (row 0 = its LVLR) */
                       : (le32(dm) == 2 ? 2u : 0u);    /* C177: a Driver 2 pack's rows (rule 2) / Driver 1's rule */
            static int boxes = -1;   /* CHI_C42E_BOX=0: Driver 1's box for the player too (tests) */
            if (boxes < 0) { const char* e = getenv("CHI_C42E_BOX"); boxes = !(e && *e == '0'); }
            int pm = chi_c204_player_model();
            if (boxes && pm) {                         /* C204 1b: the taken model's box (CBXT / SPBX; 0 = Driver 1's) */
                int32_t bx = pm == 5 ? (int16_t)psx_mod_read_half(0x800933ACu) : (int16_t)psx_mod_read_half(CBXT + 8u * (uint32_t)pm);
                int32_t bz = pm == 5 ? (int16_t)psx_mod_read_half(0x800933B0u) : (int16_t)psx_mod_read_half(CBXT + 8u * (uint32_t)pm + 2u);
                if (bx > 0 && bz > 0) { w[1] = (uint32_t)bx; w[2] = (uint32_t)bz; w[3] = (uint32_t)((bx * 169 + 93) / 186) | ((uint32_t)s_spc_reach << 16); }
                s_player_reach = 0;
            } else if (boxes && s_car_box_n == 12u) {
                uint32_t c = psx_mod_read_word(0x8009683Cu) & 3u;
                int32_t bx = s_car_box[3 * c], bz = s_car_box[3 * c + 2];
                if (bx > 0 && bz > 0) {                /* D1 scenery width 169 vs car-car 186: the same ratio */
                    w[1] = (uint32_t)bx; w[2] = (uint32_t)bz; int32_t ex = (bz * 585 + 260) / 520 - 585, ey = (bx * 209 + 93) / 186 - 209;   /* broad-phase extra reach */
                    int32_t reach = (ex > 0 ? ex : 0) + (ey > 0 ? ey : 0);
                    s_player_reach = reach;                          /* C40: the player's own extra (per-car pad) */
                    /* R35 (user: a slow touch on the bus / fire engine threw the car away): the broad phase admits a pair only
                     * within Driver 1's 209 / 585 + 90 + this margin, so a bus box (870 + 154 offset) was tested only once
                     * the boxes overlapped deeply -> a huge push-out. The margin covers the loaded special too (both are
                     * needed for one pair: the sum keeps player-special pairs right). */
                    reach += s_spc_reach;
                    w[3] = (uint32_t)((bx * 169 + 93) / 186) | ((uint32_t)reach << 16);
                }
            }
        }
        if (!w[3]) s_player_reach = 0;
        {   /* C40 lever 1 (exe c40m: the broad phase 0x8001FB70 reads lh t2, car + 0x16): each car's OWN broad-phase extra
             * in the pad of its matrix (MATRIX: 9 shorts + 2 pad bytes; 0 in 600 RAM dumps, cleared when a car record
             * is re-initialised, rewritten here every vblank). Before, the player's + the special's reach went to EVERY
             * car (R35): every traffic pair passed the broad phase and the C82 window and ran the full SAT (C40 day 1:
             * FUN_80067A44 2.3 %, GlobalTimeStep pair loop 3.3 % of guest time). Player: its D2 box's reach; model 5:
             * the special's; others 0 = Driver 1's 90. D1 cities: all 0. */
            for (uint32_t c = 0; c < 25u; c++) {
                int32_t ex = c == 0u ? (c627_giant_car(0u) ? c627_reach0() : s_player_reach) : 0;   /* #204 C627 GIANT */
                if (c == 24u) {                      /* C221: the empty own car keeps its reach (c204 own_box_step) */
                    int32_t hx, hz, re;
                    if (chi_c204_left_own_box(&hx, &hz, &re)) ex = re;
                }
                if (c && s_spc_reach && (psx_mod_read_byte(0x80098950u + 0x50u * (c - 1u) + 0x10u) & 7u) == 5u) ex += s_spc_reach;
                uint32_t a = 0x8009B0A4u + 0x18Cu * c + 0x16u;
                if ((int16_t)psx_mod_read_half(a) != (int16_t)ex) psx_mod_write_half(a, (uint16_t)(int16_t)ex);
            }
        }
        static const uint32_t gpw[4] = { 0x80093380u, 0x80093384u, 0x80093388u, 0x8009338Cu };   /* zero block, see exe_patches C42E */
        for (int i = 0; i < 4; i++)
            if (psx_mod_read_word(gpw[i]) != w[i]) psx_mod_write_word(gpw[i], w[i]);
    }
    /* C42/C53: car set 4's cosmetics rows (wheel / light positions) at 0x800A16A0, where entry 4 of the
     * exe's base table points (exe_patches COSMETICS); LoadCosmetics copies them at level load */
    if (cs == 4u) {
        int t = s_chi_night ? 1 : 0;
        uint32_t nw = s_cos_n[t] == 250u ? 250u : (s_cos_n[t] == 200u ? 200u : 0u);   /* 10 rows (c42m: entries 1..5 = rows 5..9) */
        /* C166 sweep (01.11.): a new car pack must rewrite the rows even when the first / last words match (two Driver 1
         * packs with the same head light word kept the first pack's wheel rows) */
        static uint32_t cos_gen = 0xFFFFFFFFu;
        if (nw && (cos_gen != s_pack_gen || psx_mod_read_word(0x800A16A0u) != s_cos[t][0]
                   || psx_mod_read_word(0x800A16A0u + 4u * (nw - 1u)) != s_cos[t][nw - 1u])) {
            cos_gen = s_pack_gen;
            for (uint32_t i = 0; i < nw; i++) psx_mod_write_word(0x800A16A0u + 4u * i, s_cos[t][i]);
            fprintf(stdout, "driver.chicago: C42 cosmetics rows (%s) written to 0x800A16A0\n", t ? "night" : "day");
        }
    }
    /* The exe patches live in the generated native code, not in RAM (RAM keeps the original image), so the
     * static patch cannot be detected by reading RAM; plugin and generated code are built together from one
     * source state, so this build always has it. s_day_words stays only as documentation of the sites. */
    (void)s_day_words;
}

static void carry_release(void);
