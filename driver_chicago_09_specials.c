/* driver_chicago_09_specials.c: part 9 of 15 of driver_chicago.c (C897).
 * #included by driver_chicago.c in this order, not compiled alone; it uses the statics of the parts before it.
 * Holds:
 *   - Driver 2's special vehicles: slot swap, spawn table, damage (C42, C200, C316, C578)
 *   - ALL BUSES (C628, C637)
 ==== C897 end of the part header ==== */
/* C42 r3 (c) (Infrastructure 18.10.): Driver 2's regional special vehicles (user R32: option B). Driver 2 (spool.c
 * CheckSpecialSpool) puts SpecialByRegion[area] + 7 into the special slot when no car uses it. Here resident model 5 is
 * the special: assets/specials_<day|night>.bin (convert polish_specials) carries the four specials (8, 9, 10, 12) with
 * their polygons remapped to the AREA texture pages that hold them, the region -> special table and each special's area
 * mask. When the player's region asks for another special and no car uses model 5, its models are copied to mod memory
 * (pointers relocated like 0x80052944), clean / damage / low [5], cosmetics row 5, zone rows, the DentCar level row (3 =
 * no texture shift: the specials' damage textures are not in the area sets) and the wheel size are set, and polygon group 5
 * is built here (a port of FUN_0003BDC8 for a non-player, non-palettised model) into its own buffer range. The group is
 * rebuilt after every area texture load (the builder bakes tpage / CLUT words of the area pages). Model 5 spawns only
 * while the loaded area holds the special's textures; outside, group 5 is hidden. Host-only (M8: a guest spool like
 * Driver 2's). */
#define SPC_STRUCT   (0x800A1078u + 5u * 0x3Cu)
#define SPC_BUF_IDX  1402u                      /* group 5 entries start here in the car polygon buffer (PCAP_D2 + 2) */
#define SPC_BUF_MAX  240u
static uint32_t s_spc_mem[16], s_spc_cap[16], s_spc_built_area = 0xFFFFFFFFu;

static int32_t s_spc_box[2];
/* R34 slot asset ("2CPS"): 7 header ints + slot header (page, first entry, x, y, w, h, entries, block bytes); every entry
 * ends with its slot block (texels w * h / 2 bytes, then entries x 32-byte CLUTs) */
static int32_t s_spc_slot[8];
static const uint8_t* s_spc_blk;
static uint32_t spc_first(const uint8_t* a, uint32_t n, uint32_t* blk) {
    uint32_t mg; memcpy(&mg, a, 4);
    if (mg == 0x53504332u && n >= 60u) { memcpy(s_spc_slot, a + 28, 32); *blk = (uint32_t)s_spc_slot[7]; return 60u; }
    s_spc_slot[7] = 0; *blk = 0u; return 28u;
}
static int spc_entry(const uint8_t* a, uint32_t n, uint32_t model, uint32_t* mask, const uint8_t** parts,
                     uint32_t* sizes, int32_t* wheel, const uint8_t** cos, const uint8_t** zones) {
    uint32_t cnt; memcpy(&cnt, a + 4, 4);
    uint32_t blk, p = spc_first(a, n, &blk);
    for (uint32_t i = 0; i < cnt && p + 32 + 820 <= n; i++) {
        int32_t h[8]; memcpy(h, a + p, 32);
        const uint8_t* q = a + p + 32;
        uint32_t c = (uint32_t)h[2], d = (uint32_t)h[3], l = (uint32_t)h[4];
        uint32_t pc = (c + 3u) & ~3u, pd = (d + 3u) & ~3u, pl = (l + 3u) & ~3u;
        if ((uint32_t)h[0] == model) {
            *mask = (uint32_t)h[1]; *wheel = h[5]; *cos = q; *zones = q + 100;
            s_spc_box[0] = h[6]; s_spc_box[1] = h[7];
            parts[0] = q + 820; parts[1] = q + 820 + pc; parts[2] = q + 820 + pc + pd;
            sizes[0] = c; sizes[1] = d; sizes[2] = l;
            s_spc_blk = blk && p + 32 + 820 + pc + pd + pl + blk <= n ? q + 820 + pc + pd + pl : NULL;
            return 1;
        }
        p += 32 + 820 + pc + pd + pl + blk;
    }
    return 0;
}

/* copy a model to guest memory at dst and relocate its section pointers (0x10 vertices, 0x14 polygons, 0x18 normals,
 * 0x1C point normals) to dst + offset, as the loader's 0x80052944 does */
static void spc_put_model(uint32_t dst, const uint8_t* src, uint32_t size) {
    for (uint32_t i = 0; i < size; i += 4) {
        uint32_t w = 0; memcpy(&w, src + i, (i + 4 <= size) ? 4 : size - i);
        psx_mod_write_word(dst + i, w);
    }
    for (uint32_t f = 0x10; f <= 0x1C; f += 4) {
        uint32_t off; memcpy(&off, src + f, 4);
        psx_mod_write_word(dst + f, dst + off);
    }
}

/* FUN_0003BDC8 for a model with a2 = a3 = stack = 0 (AI, not palettised): passes 2 (0x14, 0x16), 3 (0x15, 0x17), 4 (0, 1);
 * entry = 6 words (vertex bytes, normal bytes, CLUT << 16 | uv0, tpage << 16 | uv1, uv2 (| uv3 << ...), polygon index) */
static uint32_t spc_build_group(uint32_t model, uint32_t sa, uint32_t buf, uint32_t cap) {
    static const uint8_t psize[32] = { 8, 12, 16, 24, 20, 20, 28, 32, 8, 12, 16, 16, 0, 0, 0, 0,   /* 0x80089F1C */
                                       12, 12, 12, 16, 20, 20, 24, 24, 0, 0, 0, 0, 0, 0, 0, 0 };
    static const uint32_t cnt_field[7] = { 0x10, 0x18, 0x00, 0x08, 0x30, 0x20, 0x28 };
    static const uint32_t ptr_field[7] = { 0x14, 0x1C, 0x04, 0x0C, 0x34, 0x24, 0x2C };
    uint32_t polys = psx_mod_read_word(model + 0x14u), np = psx_mod_read_half(model + 0xEu);
    uint32_t n = 0;
    for (int k = 0; k < 7; k++) { psx_mod_write_word(sa + cnt_field[k], 0); psx_mod_write_word(sa + ptr_field[k], buf); }
    psx_mod_write_word(sa + 0x38u, psx_mod_read_word(model + 0x10u));
    uint32_t p2w2 = 0, p2w3 = 0;   /* struct 0's first pass-2 entry: CLUT / tpage halves for the flat polygons (FUN_0003BBF8) */
    {
        uint32_t s0p = psx_mod_read_word(0x800A1078u + 0x04u);
        if ((s0p & 0x1FFFFFFFu) >= 0x10000u) { p2w2 = psx_mod_read_word(s0p + 8u) & 0xFFFF0000u; p2w3 = psx_mod_read_word(s0p + 12u) & 0xFFFF0000u; }
    }
    static const int passes[3] = { 2, 3, 4 };
    for (int pi = 0; pi < 3; pi++) {
        int pass = passes[pi];
        uint32_t start = n, q = polys;
        for (uint32_t idx = 0; idx < np && n + 2 <= cap; idx++) {
            uint8_t b[32] = { 0 };
            uint32_t t = psx_mod_read_byte(q) & 31u, sz = psize[t] ? psize[t] : 4u;
            for (uint32_t j = 0; j < sz && j < 32; j++) b[j] = (uint8_t)psx_mod_read_byte(q + j);
            q += sz;
            uint32_t e = buf + 24u * n, w[6] = { 0, 0, 0, 0, 0, idx };
            int add = 0;
            uint32_t page = b[1], tex = (uint32_t)b[2] | ((uint32_t)b[3] << 8);
            uint32_t clut = page < 128u && tex < 32u ? psx_mod_read_half(0x80087030u + 2u * (page * 32u + tex)) : 0u;
            uint32_t tp = page < 128u ? psx_mod_read_half(0x80086F30u + 2u * page) : 0u;
#define U16(o) ((uint32_t)b[o] | ((uint32_t)b[(o) + 1] << 8))
            if (pass == 4 && t == 0) {
                w[0] = b[1] | (b[2] << 8) | (b[3] << 16); w[2] = p2w2; w[3] = p2w3; add = 1;
            } else if (pass == 4 && t == 1) {
                w[0] = b[4] | (b[5] << 8) | (b[6] << 16); w[2] = p2w2; w[3] = p2w3;
                for (int j = 0; j < 6; j++) psx_mod_write_word(e + 4u * (uint32_t)j, w[j]);
                n++; e += 24u;
                w[0] = b[4] | (b[6] << 8) | (b[7] << 16); add = 1;
            } else if (pass == 2 && t == 0x14) {
                w[0] = b[4] | (b[5] << 8) | (b[6] << 16); w[2] = (clut << 16) | U16(8); w[3] = (tp << 16) | U16(10); w[4] = U16(12); add = 1;
            } else if (pass == 3 && t == 0x15) {
                w[0] = b[4] | (b[5] << 8) | ((uint32_t)b[7] << 16) | ((uint32_t)b[6] << 24);
                w[2] = (clut << 16) | U16(8); w[3] = (tp << 16) | U16(10); w[4] = (U16(12) << 16) | U16(14); add = 1;
            } else if (pass == 2 && t == 0x16) {
                w[0] = b[4] | (b[5] << 8) | (b[6] << 16); w[1] = b[8] | (b[9] << 8) | (b[10] << 16);
                w[2] = (clut << 16) | U16(12); w[3] = (tp << 16) | U16(14); w[4] = U16(16); add = 1;
            } else if (pass == 3 && t == 0x17) {
                w[0] = b[4] | (b[5] << 8) | ((uint32_t)b[7] << 16) | ((uint32_t)b[6] << 24);
                w[1] = b[8] | (b[9] << 8) | ((uint32_t)b[11] << 16) | ((uint32_t)b[10] << 24);
                w[2] = (clut << 16) | U16(12); w[3] = (tp << 16) | U16(14); w[4] = (U16(16) << 16) | U16(18); add = 1;
            }
#undef U16
            if (add) {
                for (int j = 0; j < 6; j++) psx_mod_write_word(e + 4u * (uint32_t)j, w[j]);
                n++;
            }
        }
        uint32_t fi = pass == 2 ? 2u : (pass == 3 ? 3u : 4u);
        psx_mod_write_word(sa + cnt_field[fi], n - start);
        psx_mod_write_word(sa + ptr_field[fi], buf + 24u * start);
    }
    return n;
}

/* R34: upload the special's slot block (texels into the slot rectangle of the slot page's tpage, CLUTs into the VRAM
 * spots of the page's reserved entries, as the page loader placed them: tpage 0x80086F30[page], CLUT 0x80087030[page * 32
 * + entry]). check != 0: only report whether VRAM still holds it (sampled). */
/* R35 (user: a fire-truck region "completely messed up the loaded memory"): the GP0 0xA0 upload (vram_upload) feeds the
 * GPU's command stream; when the game is itself mid-way through a CPU -> VRAM transfer or a command (area texture
 * streaming), the injected words became its pixel / parameter data and corrupted VRAM. The slot is now written straight
 * into the runtime's VRAM (+ dirty rows + the renderer's mirror, like a completed GP0 transfer), bounds-checked, without
 * touching the GP0 state. Host-only. */
uint16_t* gpu_get_vram_ptr(void);
void gr_vram_transfer_in(int x, int y, int w, int h, const uint16_t* data);
void gpu_vram_dirty_mark_rows(uint32_t y0, uint32_t h);
int gpu_c777_active(void);                                /* C777 (#297, runtime gpu_render.c; PSX_C777, default OFF) */
static int vram_put(int x, int y, int w, int h, const uint16_t* px) {
    /* C777 (#297): with the GPU worker on, the block goes into the worker's stream only (its backend writes the VRAM array in
     * stream order, as the second write below did) instead of a fence + a direct write first: every later main-thread VRAM
     * reader fences or re-reads, draws queued before / after see the same VRAM as before. Per-frame users: C147 / C746 colour
     * cycles, C553's put-back. */
    if (gpu_c777_active()) {
        if (x < 0 || y < 0 || w <= 0 || h <= 0 || x + w > 1024 || y + h > 512) return 0;
        gpu_vram_dirty_mark_rows((uint32_t)y, (uint32_t)h);
        gr_vram_transfer_in(x, y, w, h, px);
        return 1;
    }
    uint16_t* v = gpu_get_vram_ptr();
    if (!v || x < 0 || y < 0 || w <= 0 || h <= 0 || x + w > 1024 || y + h > 512) return 0;
    for (int r = 0; r < h; r++) memcpy(v + (size_t)(y + r) * 1024u + (size_t)x, px + (size_t)r * (size_t)w, (size_t)w * 2u);
    gpu_vram_dirty_mark_rows((uint32_t)y, (uint32_t)h);
    gr_vram_transfer_in(x, y, w, h, px);
    return 1;
}
static int spc_slot_upload(const uint8_t* blk, int check) {
    if (!blk || s_spc_slot[7] <= 0) return 0;
    uint32_t page = (uint32_t)s_spc_slot[0] & 63u, base = (uint32_t)s_spc_slot[1], n = (uint32_t)s_spc_slot[6];
    uint32_t sx = (uint32_t)s_spc_slot[2], sy = (uint32_t)s_spc_slot[3], w = (uint32_t)s_spc_slot[4], h = (uint32_t)s_spc_slot[5];
    uint32_t tp = psx_mod_read_half(0x80086F30u + 2u * page);
    int vx = (int)((tp & 15u) * 64u + sx / 4u), vy = (int)(((tp >> 4) & 1u) * 256u + sy), vw = (int)(w / 4u);
    static uint16_t px[64 * 256];
    /* bounds: the slot must lie inside its own 64 x 256 tpage, the block inside the asset entry */
    if (w == 0u || h == 0u || w > 256u || sx + w > 256u || sy + h > 256u || (uint32_t)vw * h > sizeof px / 2u
        || (uint32_t)s_spc_slot[7] < w * h / 2u + 32u * n || n > 32u) return 0;
    memcpy(px, blk, (size_t)vw * h * 2u);
    if (check) {
        if (!vram_matches(vx, vy, vw, (int)h, px)) return 0;
    } else if (!vram_put(vx, vy, vw, (int)h, px)) return 0;
    for (uint32_t j = 0; j < n && base + j < 32u; j++) {
        uint32_t c = psx_mod_read_half(0x80087030u + 2u * (page * 32u + base + j));
        uint16_t cl[16]; memcpy(cl, blk + w * h / 2u + 32u * j, 32);
        int cx = (int)((c & 0x3Fu) * 16u), cy = (int)((c >> 6) & 0x1FFu);
        if (!c || cx + 16 > 1024 || cy >= 512) continue;
        if (check) {
            const uint16_t* cr = gpu_c777_rect(cx, cy, 16, 1);   /* C777 (#297) */
            if ((cr ? cr[1] : gpu_vram_peek(cx + 1, cy)) != cl[1] || (cr ? cr[15] : gpu_vram_peek(cx + 15, cy)) != cl[15]) return 0;
        }
        else vram_put(cx, cy, 16, 1, cl);
    }
    return 1;
}

static uint32_t s_spc_vb;
static int c485_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C485"); v = e && *e == '1'; } return v; }
/* SPAWN (16 bytes at 0x800932B8, see the c42m comment in the vblank caller): the civilian model by rand & 15; model 5 only while
 * the loaded special is valid. Written by the vblank caller and (C200) by the per-frame specials pass with the same inputs. */
static void c628_spawn(uint32_t cs, uint8_t sp[16], int m5);   /* C628 (#205, chicago/c628/c628_buses.c; CHI_C628, default off) */
static void spawn_table_write(uint32_t cs) {
    uint8_t sp[16];
    int c628_m5 = 0;                                     /* C628: model 5 may spawn now */
    for (int i = 0; i < 16; i++) sp[i] = (uint8_t)(2 + (i & 1));
    if (cs == 4u) {
        int m4 = psx_mod_read_word(0x800A1AC0u) != 0u;
        int m5 = (s_spc[(s_chi_night ? 1 : 0) + (s_lvl_xd ? 2 : 0)] ? (int)s_spc_valid : 1) && psx_mod_read_word(0x800A1AC4u) != 0u;
        /* C485 (Infrastructure #175, CHI_C485=1, runtime, default OFF): Driver 2 never puts its secret car (model 12) into traffic:
         * civ_ai.c PingInCivCar adds the special slot to modelRandomList only while residentCarModels[SPECIAL_CAR_SLOT] != 12
         * (spool.c SpecialByRegion still loads 12 in Chicago area 0 / Havana area 10 / Las Vegas area 12 / Rio area 1) */
        if (m5 && s_spc_cur == 12u && c485_on()) m5 = 0;
        c628_m5 = m5 && m4;
        static const uint8_t d2[16] = { 2, 3, 2, 3, 2, 3, 2, 3, 4, 4, 4, 4, 2, 3, 4, 5 };
        for (int i = 0; i < 16; i++) {
            uint8_t m = d2[i];
            if ((m == 4 && !m4) || (m == 5 && !m5)) m = (uint8_t)(2 + (i & 1));
            if (m == 5 && !m4) m = (uint8_t)(2 + (i & 1));
            sp[i] = m;
        }
    }
    c628_spawn(cs, sp, c628_m5);                         /* C628 ALL BUSES (#205): no change while the cheat / CHI_C628 is off */
    /* only once the mod plan is in RAM (PCAVE's first word there): the plan's expected-byte guard at the exe entry
     * would reject the whole plan (boot unmodified) if this text page already held the plugin's bytes */
    for (int i = 0; i < 4 && psx_mod_read_word(0x800932C8u) == 0x8F87CC30u; i++) {
        uint32_t w = (uint32_t)sp[4 * i] | ((uint32_t)sp[4 * i + 1] << 8) | ((uint32_t)sp[4 * i + 2] << 16) | ((uint32_t)sp[4 * i + 3] << 24);
        if (psx_mod_read_word(0x800932B8u + 4u * (uint32_t)i) != w) psx_mod_write_word(0x800932B8u + 4u * (uint32_t)i, w);
    }
}
/* C200: the specials pass once per game frame (GlobalTimeStep entry: after the dispatcher's spawns, before the physics) */
static void c200_specials_frame(void) {
    if (!c200_on()) return;
    static uint32_t lf = 0xFFFFFFFFu;
    uint32_t fc = psx_mod_read_word(0x800970D8u);
    if (fc == lf) return;
    lf = fc;
    specials_vblank(s_spc_cs, 1);
    spawn_table_write(s_spc_cs);
}
/* C188: C162's spawn lift (a fresh AI car of model m gets COS row 0 - row m on y) ran in the vblank loop, so it landed at a
 * different game-frame phase in a replay (the replayed car got its lift a frame earlier or later -> another drop, another
 * path; Driver 2 cities only, car set 4). Now once per game frame at GlobalTimeStep's entry (after the dispatcher's spawns and
 * C129's placements, before the physics): 'fresh' = model changed or moved > 3000 since the previous game frame; a frame
 * counter that does not follow on (level start, replay start, rewind) only records. Same rule, deterministic. CHI_C188=0 =
 * the vblank loop. Host-only (M8: the spawn site FUN_80020A64 indexes COS by the AI record's model). */
static int c188_on(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C188"); on = !(e && *e == '0'); }
    return on;
}
/* C578 (Infrastructure #192, 20.11., user probe 55 snap 56: 'buses (e.g. Chicago) spawn slightly too high and bounce'): a Driver 2-city
 * traffic car is placed by C129's c3_place at Driver 2's InitCar height for ITS model (C285: ground on the lane's level - the model's
 * cosmetics rest offset, civ_ai.c InitCar MapHeight - wheelDisp.vy); in the same game frame C162's lift (below, after the
 * placements) saw the car as 'fresh' (moved > 3000) and added (row 0 - row m) a second time - the player's row against the car's:
 * ~0 for a civilian next to a civilian-sized player car, but a bus (row -257 against -150) started ~100 off its rest height and
 * dropped / bounced. CHI_C578 (runtime, default OFF; =1 on): a car c3_place placed this frame keeps its height (no lift). Test aid
 * CHI_C578_LOG=1: every fresh car's model, lift, start y and its y range over the next 60 game frames. Host-only like C129 / C162. */
static uint32_t s_c578_fc[25];
static int c578_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C578"); v = e && *e == '1'; } return v; }
static void c578_mark(uint32_t car) {
    uint32_t i = (car - 0x8009B0A4u) / 0x18Cu;
    if (i >= 1u && i < 25u) s_c578_fc[i] = psx_mod_read_word(0x800970D8u) | 0x80000000u;
}
int chi_c229_left_slot(int k);                     /* C229: c204_plugin.c, 1 = car slot k is a car Tanner left */
static void c162_lift_frame(void) {
    static int32_t last_x[25], last_z[25]; static uint8_t last_m[25]; static uint32_t last_fc = 0xFFFFFFFFu;
    static int c162_spawn = -1;
    if (!c188_on()) return;
    uint32_t fc = psx_mod_read_word(0x800970D8u);
    if (fc == last_fc) return;                           /* once per game frame */
    int contiguous = last_fc != 0xFFFFFFFFu && fc == last_fc + 1u;
    last_fc = fc;
    uint32_t cs = chicago_active() ? (s_chi_night ? (s_carsets >> 8) & 0xFFu : s_carsets & 0xFFu) : 0u;
    int t = (s_chi_night ? 1 : 0) + (s_lvl_xd && s_spc[2 + (s_chi_night ? 1 : 0)] ? 2 : 0);
    if (cs != 4u || !s_spc[t] || s_spc_n[t] < 28u || !psx_mod_game_started()) contiguous = 0;
    if (c162_spawn < 0) { const char* e = getenv("CHI_C162_SPAWN"); c162_spawn = !(e && *e == '0'); }
    int32_t wy0 = (int32_t)(int16_t)psx_mod_read_half(0x800A0E20u + 66u), wym[6];
    for (int m = 0; m < 6; m++) wym[m] = (int32_t)(int16_t)psx_mod_read_half(0x800A0E20u + 100u * (uint32_t)m + 66u);
    int32_t dyw = wym[2] - wym[5];
    for (uint32_t i = 1; i < 25u; i++) {
        uint32_t car = 0x8009B0A4u + 0x18Cu * i, rec = 0x80098950u + 0x50u * (i - 1u);
        int32_t cx = fr32(car + 0x18u), cz = fr32(car + 0x20u);
        uint8_t cm = psx_mod_read_byte(rec + 0x10u);
        int live = (cx | fr32(car + 0x1Cu) | cz) != 0;
        int fresh = contiguous && live && (last_m[i] != cm || abs(cx - last_x[i]) + abs(cz - last_z[i]) > 3000);
        last_x[i] = live ? cx : 0; last_z[i] = live ? cz : 0; last_m[i] = live ? cm : 0xFF;
        if (fresh && chi_c229_left_slot((int)i)) fresh = 0;   /* C229: a car Tanner left sits at its own height */
        int placed = s_c578_fc[i] == (fc | 0x80000000u);     /* C578 (#192): c3_place set its model's own height this frame */
        int32_t lift = 0;
        if (fresh && placed && c578_on()) fresh = 0;
        if (fresh && c162_spawn && cm >= 1u && cm <= 5u) {
            int32_t d = wy0 - wym[cm];
            if (d != 0 && d > -1000 && d < 1000) {
                psx_mod_write_word(car + 0x1Cu, (uint32_t)(fr32(car + 0x1Cu) + d));
                psx_mod_write_word(car + 0x28u, (uint32_t)(fr32(car + 0x28u) + d * 16));
                lift = d;
            }
        } else if (fresh && !c162_spawn && cm == 5u && dyw > 0 && dyw < 1000) {
            psx_mod_write_word(car + 0x1Cu, (uint32_t)(fr32(car + 0x1Cu) + dyw));
            psx_mod_write_word(car + 0x28u, (uint32_t)(fr32(car + 0x28u) + dyw * 16));
        }
        {   /* C578 test aid (CHI_C578_LOG=1): the y range of a fresh / placed car over its next 60 game frames */
            static int lg = -1; static int32_t y0[25], ymin[25], ymax[25]; static uint32_t f0[25]; static int32_t lf[25]; static uint8_t pl[25], on[25], mm[25];
            if (lg < 0) { const char* e = getenv("CHI_C578_LOG"); lg = e && *e == '1'; }
            if (lg) {
                int32_t y = fr32(car + 0x1Cu);
                if (live && (fresh || placed)) { on[i] = 1; f0[i] = fc; y0[i] = ymin[i] = ymax[i] = y; lf[i] = lift; pl[i] = (uint8_t)placed; mm[i] = cm; }
                else if (on[i]) {
                    if (!live || cm != mm[i]) on[i] = 0;
                    else {
                        if (y < ymin[i]) ymin[i] = y;
                        if (y > ymax[i]) ymax[i] = y;
                        if (fc - f0[i] >= 60u) {
                            fprintf(stdout, "driver.chicago: C578 settle f%u car %u model %u placed %d lift %d y0 %d min %+d max %+d y60 %+d" "\n",
                                    (unsigned)f0[i], i, (unsigned)mm[i], (int)pl[i], (int)lf[i], (int)y0[i], (int)(ymin[i] - y0[i]), (int)(ymax[i] - y0[i]), (int)(y - y0[i]));
                            on[i] = 0;
                        }
                    }
                }
            }
        }
    }
}
/* C316 (Infrastructure #98): the loaded level's specials asset holds model m (u2_create_car waits for it, u2_plugin.c) */
static int c316_spc_has(uint32_t m) {
    int t = (s_chi_night ? 1 : 0) + (s_lvl_xd && s_spc[2 + (s_chi_night ? 1 : 0)] ? 2 : 0);
    const uint8_t* a = s_spc[t];
    uint32_t an = s_spc_n[t], mk, sz[3]; int32_t wh; const uint8_t *pt[3], *co, *zn;
    if (!a || an < 28u) return 0;
    int32_t box[2] = { s_spc_box[0], s_spc_box[1] }; const uint8_t* blk = s_spc_blk;
    int ok = spc_entry(a, an, m, &mk, pt, sz, &wh, &co, &zn);
    s_spc_box[0] = box[0]; s_spc_box[1] = box[1]; s_spc_blk = blk;   /* (spc_entry sets the current entry's globals) */
    return ok;
}
#include "chicago/c628/c628_buses.c"   /* C628 ALL BUSES (#205): bus / truck spawns + the city's bus special (CHI_C628, default off) */
#include "chicago/c637/c637_slots.c"   /* C637 (#208): ALL BUSES rework - the bus owns models 1..4 (cops too) on all 8 maps (CHI_C637, default off) */
static void specials_vblank(uint32_t cs, int frame) {
    if (!frame || !c200_on()) s_spc_vb++;
    /* C98 (cheats 5 menu strip / black box, Polish's VRAM diff): chicago_active() and game_started stay true after quitting
     * to the menu, so the 64-vblank slot check re-uploaded the special's block (VRAM x704-767 y128-255) over the
     * frontend's sprites. Nothing here while no level runs (C84 heartbeat: in-level hooks within LVL_BEAT_MAX vblanks;
     * the FRONTEND mark word can survive in RAM during a level, so it is not used). */
    int in_level = s_lvl_seen && s_vbl_n - s_lvl_beat <= LVL_BEAT_MAX;   /* else: the 'off' branch below (state reset) */
    int t = (s_chi_night ? 1 : 0) + (s_lvl_xd && s_spc[2 + (s_chi_night ? 1 : 0)] ? 2 : 0);
    const uint8_t* a = s_spc[t];
    uint32_t an = s_spc_n[t];
    if (!in_level || cs != 4u || !a || an < 28u || !s_pbuf || !chicago_active() || !psx_mod_game_started()
        || psx_mod_read_word(0x800A1AC4u) == 0u) {
        if (s_c628_d1) { s_spc_cur = 0; s_spc_valid = 0; s_spc_built_area = 0xFFFFFFFFu; return; }   /* C628 r2 (#205): the Driver 1 bus owns model 5 */
        if (psx_mod_read_word(0x800933ACu)) psx_mod_write_word(0x800933ACu, 0u);
        if (psx_mod_read_word(0x800933B0u)) psx_mod_write_word(0x800933B0u, 0u);
        if (psx_mod_read_word(0x800933B4u)) psx_mod_write_word(0x800933B4u, 0u);
        if (psx_mod_read_word(0x800933BCu)) psx_mod_write_word(0x800933BCu, 0u);
        if (psx_mod_read_word(0x800933C0u)) psx_mod_write_word(0x800933C0u, 0u);
        s_spc_reach = 0;
        if (s_spc_valid && s_lvl_seen && cs == 4u && chicago_active() && psx_mod_game_started())   /* #88 C296 probe: an in-level reset */
            fprintf(stdout, "driver.chicago: C296 specials reset in a level: beat gap %u vblanks at frame %u (in_level %d)\n",
                    (unsigned)(s_vbl_n - s_lvl_beat), (unsigned)psx_mod_read_word(0x800970D8u), in_level);
        static int dbg_once;
        if (cs == 4u && !dbg_once && getenv("CHI_SPC_DEBUG")) {
            fprintf(stderr, "driver.chicago: specials off: asset %p n %u pbuf %08x chi %d started %d clean5 %08x\n", (void*)a, an,
                    s_pbuf, chicago_active(), psx_mod_game_started(), psx_mod_read_word(0x800A1AC4u));
            dbg_once = 1;
        }
        s_spc_cur = 0; s_spc_valid = 0; s_spc_built_area = 0xFFFFFFFFu;
        return;
    }
    if (c200_on() && !frame) return;                     /* C200: the rest runs once per game frame (c200_specials_frame) */
    if (psx_mod_read_word(AREA_LOADING_FLAG)) return;
    int32_t hdr[7]; memcpy(hdr, a, 28);
    if (((uint32_t)hdr[0] != 0x53504331u && (uint32_t)hdr[0] != 0x53504332u) || hdr[4] <= 0) return;
    uint32_t rx_n = (uint32_t)hdr[2], rz_n = (uint32_t)hdr[3];
    if (rx_n * rz_n > an) return;
    const uint8_t* regs = a + an - rx_n * rz_n;
    int32_t px = fr32(0x8009B0BCu), pz = fr32(0x8009B0C4u);
    int32_t rx = (px + hdr[5]) / hdr[4], rz = (pz + hdr[6]) / hdr[4];
    uint32_t want = (rx >= 0 && rz >= 0 && (uint32_t)rx < rx_n && (uint32_t)rz < rz_n) ? regs[(uint32_t)rz * rx_n + (uint32_t)rx] : 0u;
    uint32_t area = psx_mod_read_word(0x800972C0u) & 0xFFu;
    {   /* like Driver 2 (SpecialByRegion[LoadedArea]): the special of the LOADED area (the one whose textures it holds);
         * the region's own special only when no special covers the loaded area */
        uint32_t cnt; memcpy(&cnt, a + 4, 4);
        uint32_t blk, p = spc_first(a, an, &blk);
        for (uint32_t i = 0; i < cnt && p + 32 + 820 <= an; i++) {
            int32_t h[8]; memcpy(h, a + p, 32);
            if (((uint32_t)h[1] >> (area & 31u)) & 1u) { want = (uint32_t)h[0]; break; }
            p += 32 + 820 + (((uint32_t)h[2] + 3u) & ~3u) + (((uint32_t)h[3] + 3u) & ~3u) + (((uint32_t)h[4] + 3u) & ~3u) + blk;
        }
    }
    {   /* C316 (Infrastructure #98, CHI_C316_SPC): a running Driver 2 mission's car target of a special model (M6 / M7: the van,
         * car 4 = the CHI_C316_VAN asset entry; Havana / Las Vegas / Rio targets of models 8..11) gets its own model in the
         * special slot, as Driver 2's residentModels load it (CreateStationaryCivCar matches the target's external model) */
        want = c628_special_want(want);                  /* C628 ALL BUSES (#205): the city's bus; the mission overrides below win */
        uint32_t ov = u2_spc_override();
        if (ov && c316_spc_has(ov)) want = ov;
        uint32_t dv = c309_spc_override();               /* C328 round 3: the Driver 2 demo's own special */
        if (dv && c316_spc_has(dv)) want = dv;
        uint32_t sv = c528_spc_override();               /* C528 (#183): Take a Ride's PrepareSecretCar (model 12) */
        if (sv && c316_spc_has(sv)) want = sv;
    }
    int used = 0;                                        /* any car using model 5 */
    /* R35 (user: buses spawn too high and bounce): the civilian spawn puts every car at the civilians' ride height; the
     * special rests lower in y by the difference of the cosmetics rows' wheel y (row 5 vs model 2's row: bus -257 vs
     * -150), so it dropped / bounced. A newly placed model-5 car gets that difference added (y and the x16 copy), i.e.
     * it spawns with its wheels on the road. Host-only (M8: the spawn sites add the model's wheel y). */
    static int32_t last_x[25], last_z[25]; static uint8_t last_m[25]; static uint32_t last_vb;   /* C88: 24 AI cars */
    int contiguous = (s_spc_vb == last_vb + 1u);      /* this loop also ran on the previous vblank */
    last_vb = s_spc_vb;
    /* C162 (Infrastructure #5 31.10., runner c162_ride): the spawn (FUN_80020A64 with the car's model byte still 0) puts a new
     * AI car at the PLAYER's ride height (COS row 0), not the civilians': R35's row 2 - row 5 was the same number only while
     * the player drove a civilian-sized car. With a car pack (bus as the player: row 0 -282) every civilian spawned ~146
     * high and dropped. Now a fresh car of model m (1..5) gets row 0 - row m (y and the x16 copy) = it spawns at its own
     * ride height. Host-only (M8: FUN_80020A64 indexes COS by the AI record's model). CHI_C162_SPAWN=0: R35's model-5 rule. */
    static int c162_spawn = -1;
    if (c162_spawn < 0) { const char* e = getenv("CHI_C162_SPAWN"); c162_spawn = !(e && *e == '0'); }
    int32_t wy0 = (int32_t)(int16_t)psx_mod_read_half(0x800A0E20u + 66u), wym[6];
    for (int m = 0; m < 6; m++) wym[m] = (int32_t)(int16_t)psx_mod_read_half(0x800A0E20u + 100u * (uint32_t)m + 66u);
    int32_t dyw = wym[2] - wym[5];                       /* R35 rule (CHI_C162_SPAWN=0) */
    int vb_lift = !c188_on();                            /* C188: the lift runs per game frame (c162_lift_frame) */
    for (uint32_t i = 1; i < 25u; i++) {
        uint32_t car = 0x8009B0A4u + 0x18Cu * i, rec = 0x80098950u + 0x50u * (i - 1u);
        int32_t cx = fr32(car + 0x18u), cz = fr32(car + 0x20u);
        uint8_t cm = psx_mod_read_byte(rec + 0x10u);
        int live = (cx | fr32(car + 0x1Cu) | cz) != 0;
        int fresh = vb_lift && contiguous && live && (last_m[i] != cm || abs(cx - last_x[i]) + abs(cz - last_z[i]) > 3000);
        last_x[i] = live ? cx : 0; last_z[i] = live ? cz : 0; last_m[i] = live ? cm : 0xFF;
        if (fresh && chi_c229_left_slot((int)i)) fresh = 0;   /* C229: a car Tanner left sits at its own height */
        if (fresh && c162_spawn && cm >= 1u && cm <= 5u) {
            int32_t d = wy0 - wym[cm];
            if (d != 0 && d > -1000 && d < 1000) {
                psx_mod_write_word(car + 0x1Cu, (uint32_t)(fr32(car + 0x1Cu) + d));
                psx_mod_write_word(car + 0x28u, (uint32_t)(fr32(car + 0x28u) + d * 16));
            }
        } else if (fresh && cm == 5u && dyw > 0 && dyw < 1000) {
            psx_mod_write_word(car + 0x1Cu, (uint32_t)(fr32(car + 0x1Cu) + dyw));
            psx_mod_write_word(car + 0x28u, (uint32_t)(fr32(car + 0x28u) + dyw * 16));
        }
        if (live && cm == 5u) {
            used = 1;
            /* R34 (user: far buses drawn wrong): the civilian spawn gives every car a palette (c42p PALT 1..5); Driver 1's
             * far draw FUN_0002E230 switches to the car-palette handlers (CLUT from the car CLUT table of car pages 5-6)
             * whenever the drawn car's palette (0x80096990) != 0, so the special's slot textures got CLUT 0 (pale box).
             * Driver 2 gives specials palette 0 (civ_ai.c: residentCarModels > 4 -> palette 0). Host-only (M8: the 4 c42p
             * sites skip PALT for model 5). */
            if (psx_mod_read_byte(rec + 0x11u)) psx_mod_write_byte(rec + 0x11u, 0u);
        }
    }
    uint32_t mask = 0, sizes[3] = { 0, 0, 0 }; int32_t wheel = 73; const uint8_t *parts[3], *cosr = NULL, *zones = NULL;
    {   static uint32_t dbg_last;
        static const char* e = (const char*)1;
        if (e == (const char*)1) e = getenv("CHI_SPC_DEBUG");
        uint32_t key = want | (area << 8) | ((uint32_t)used << 16) | (s_spc_cur << 20);
        if (e && *e == '1' && key != dbg_last) {
            int ok_ = spc_entry(a, an, want, &mask, parts, sizes, &wheel, &cosr, &zones);
            fprintf(stderr, "driver.chicago: specials: region %d,%d want %u area %u used %d cur %u entry %d mask %08x\n",
                    rx, rz, want, area, used, s_spc_cur, ok_, mask);
            dbg_last = key;
        }
    }
    /* C407 (Infrastructure #137, user probe 50 Las Vegas: 'entering a traffic ambulance, it glitches': spiky shards, other
     * colours): the loop above counts the traffic cars 1..24 only. Getting into the ambulance (Vegas's special = model 5)
     * takes its record out of traffic (C204 1b take_car -> d1_despawn), so 2 s later model 5 counted as unused and the slot
     * swapped to the area's special while car 0 still drove model 5: the new special's polygons over the ambulance's dent
     * vertices (car 0's 0x800B09BC copy) = shards; after the next DentCar the car turned into the new special (runner
     * c407_take_look: log 'C273T model 5 ... 126 verts' -> '128 verts' while driving). Driver 2 (spool.c CheckSpecialSpool)
     * walks every car_data entry INCLUDING the player's car and denies the spool while any car uses a special model
     * (residentCarModels[model] > 5). Here: car 0 driving a taken model 5 (chi_c204_player_model()) counts as a user.
     * CHI_C407 runtime, default ON since #137's window 14.11. (=0 off). PS1-native path: the same 'car 0 +2 == 5' test in the guest spool
     * check (M8 note: the special spool itself is host-only, C42 r3 (c)). */
    {
        static int c407 = -1;
        if (c407 < 0) { const char* e = getenv("CHI_C407"); c407 = !(e && *e == '0'); }   /* default ON (#137 tests 14.11.), =0 off */
        if (c407 && chi_c204_player_model() == 5) used = 1;
    }
    {   /* test aid (R35, devtest only): CHI_SPC_CYCLE=N swaps to the next special every N seconds even while one is in
         * use, to exercise the slot upload during area loads */
        static int cyc = -1; static uint32_t cyc_t;
        if (cyc < 0) { const char* e = getenv("CHI_SPC_CYCLE"); cyc = e && *e ? atoi(e) : 0; }
        if (cyc > 0 && ++cyc_t >= (uint32_t)cyc * 60u) {
            static const uint32_t order[3] = { 8u, 9u, 10u };
            static uint32_t k;
            cyc_t = 0; want = order[k++ % 3u]; used = 0;
            fprintf(stdout, "driver.chicago: C42 special cycle -> %u (area %u)\n", want, area);
        }
    }
    {   /* C485 test aid (devtest only): CHI_C485_FORCE12=1 = the secret car 12 wanted everywhere (Havana: in the asset) */
        static int f12 = -1;
        if (f12 < 0) { const char* e = getenv("CHI_C485_FORCE12"); f12 = e && *e == '1'; }
        if (f12) want = 12u;
    }
    /* S1 follow-up (21.10., user: bus textures garbled up close): a swap while a model-5 car still exists leaves that car's
     * per-car near data (dented vertices 0x800B09BC, u-shift bytes 0x800AF97A, filled at its spawn from the old special)
     * under the new special's polygons and textures: garbage up close, the far (low) model looks right. Swap only after
     * model 5 has been unused for 2 s (a car slot that is momentarily empty during a respawn no longer counts as free). */
    static uint32_t free_vb;
    int c628_now = c628_load_now(want, used);         /* C628 (#205): the first special of a level, nothing uses model 5 */
    free_vb = used ? 0u : free_vb + 1u;
    if (c200_on()) {                                     /* C200: game frames (30 / s: 60 = 2 s), reset at every game / replay start */
        s_spc_free = used ? 0u : s_spc_free + 1u;
        if (s_spc_free < 60u && !getenv("CHI_SPC_CYCLE")) used = 1;
    } else if (free_vb < 120u && !getenv("CHI_SPC_CYCLE")) used = 1;
    if (c628_now) used = 0;
    if (want && want != s_spc_cur && !used && spc_entry(a, an, want, &mask, parts, sizes, &wheel, &cosr, &zones)
        && (s_spc_slot[7] > 0 || ((mask >> (area & 31u)) & 1u)) && sizes[0] >= 0x24u) {   /* R34 slot: any area */
        uint16_t npolys; memcpy(&npolys, parts[0] + 0xE, 2);
        if (npolys > 150u) s_spc_unloadable = want;      /* model 12 (152): never pending (no spawn stop for it) */
        if (npolys <= 150u) {                            /* the AI per-car UV buffer holds 150 polygons */
            uint32_t slot = want & 15u;
            uint32_t need = ((sizes[0] + 3u) & ~3u) + ((sizes[1] + 3u) & ~3u) + ((sizes[2] + 3u) & ~3u) + 64u;
            /* C135 (probe q73 crash in the far-car drawer, Vegas -> Rio): the slot's block was allocated once with the FIRST
             * city's size and reused by every later city: Rio's special 8 (13684 bytes) wrote 224 bytes past Vegas's block
             * (13460), so its low model's tail lay in the next allocation; when that owner wrote there, FUN_8002E230 read a
             * garbage polygon type and dispatched into nowhere. Chicago 9 -> Havana 9 overflowed too (+140). The block now
             * has a capacity (at least 16 KiB, every special so far is <= 14.6 KiB) and is replaced when a bigger one comes.
             * Host-only (M8: one fixed 16 KiB special buffer per slot in guest RAM). */
            /* C268 #89 r4 (pool): one special is loaded at a time (s_spc_cur; a swap only once model 5 has been unused for 2 s),
             * so every slot can share ONE block: a per-slot 16 KiB block per special id plus a new block whenever a bigger
             * special came (the old one never freed: bump pool) crept up over a session. CHI_SPC_SHARED (runtime, =0 = the
             * per-slot blocks): one block sized max(need, 20 KiB), replaced only by a bigger special (at most once so far) */
            static int spc_shared = -1;
            if (spc_shared < 0) { const char* e = getenv("CHI_SPC_SHARED"); spc_shared = !(e && *e == '0'); }
            static uint32_t shared_mem, shared_cap;
            if (spc_shared) {
                if (need > shared_cap) {
                    uint32_t cap = need > 20480u ? (need + 1023u) & ~1023u : 20480u;
                    uint32_t nb = psx_mod_alloc_guest_memory(cap, 16u);
                    if (nb) { shared_mem = nb; shared_cap = cap; }
                }
                s_spc_mem[slot] = need <= shared_cap ? shared_mem : 0; s_spc_cap[slot] = need <= shared_cap ? shared_cap : 0;
            } else if (need > s_spc_cap[slot]) {
                uint32_t cap = need > 16384u ? (need + 1023u) & ~1023u : 16384u;
                uint32_t nb = psx_mod_alloc_guest_memory(cap, 16u);
                if (nb) { s_spc_mem[slot] = nb; s_spc_cap[slot] = cap; }
                else { s_spc_mem[slot] = 0; s_spc_cap[slot] = 0; }
            }
            uint32_t m = s_spc_mem[slot];
            if (m) {
                uint32_t mc = m, md = mc + ((sizes[0] + 3u) & ~3u), ml = md + ((sizes[1] + 3u) & ~3u);
                spc_put_model(mc, parts[0], sizes[0]);
                if (sizes[1]) spc_put_model(md, parts[1], sizes[1]);
                if (sizes[2]) spc_put_model(ml, parts[2], sizes[2]);
                psx_mod_write_word(0x800A1AC4u, mc);                       /* clean[5] */
                psx_mod_write_word(0x800A11E0u + 20u, sizes[1] ? md : mc);  /* damage[5] (DAMG6) */
                psx_mod_write_word(0x800A11F8u + 20u, sizes[2] ? ml : 0u);  /* low[5] (LOWM6) */
                for (uint32_t i = 0; i < 100u; i += 4u) { uint32_t w; memcpy(&w, cosr + i, 4); psx_mod_write_word(0x800A0E20u + 500u + i, w); }
                if (s_civ_block) {                                         /* model 5's zone rows: verts row 5, polys row 5 */
                    for (uint32_t i = 0; i < 300u; i += 4u) { uint32_t w; memcpy(&w, zones + i, 4); psx_mod_write_word(s_civ_block + 1200u + i, w); }
                    for (uint32_t i = 0; i < 420u; i += 4u) { uint32_t w; memcpy(&w, zones + 300u + i, 4); psx_mod_write_word(s_civ_block + 1500u + 1680u + i, w); }
                }
                if (s_lvl_block)                                           /* Q45 B row (3 = no shift without .spd) */
                    spd_write_row5(s_lvl_block, t, want);
                s_spc_wheel = (uint32_t)wheel;
                s_spc_cur = want;
                s_spc_built_area = 0xFFFFFFFFu;
                if (s_spc_blk) spc_slot_upload(s_spc_blk, 0);              /* R34: its textures into the slot */
                fprintf(stdout, "driver.chicago: C42 special %u loaded as model 5 (region %d,%d)\n", want, rx, rz);
            }
        }
    }
    if (!s_spc_cur) { s_spc_valid = 0; return; }
    if (!spc_entry(a, an, s_spc_cur, &mask, parts, sizes, &wheel, &cosr, &zones)) { s_spc_valid = 0; return; }
    {   /* R33 (exe_patches C42B BOXCAVE): the special's car-car box = Driver 2's colBox x 1.32 (0 = Driver 1's box);
         * R34: SPBO 0x800933B4 = the box centre's offset along the car's z axis (high half of the asset's box z word) */
        uint32_t bx = s_spc_box[0] > 0 ? (uint32_t)s_spc_box[0] : 0u, bz = (uint32_t)s_spc_box[1] & 0xFFFFu;
        uint32_t bo = (uint32_t)(int32_t)(int16_t)((uint32_t)s_spc_box[1] >> 16);
        if (psx_mod_read_word(0x800933ACu) != bx) psx_mod_write_word(0x800933ACu, bx);
        if (psx_mod_read_word(0x800933B0u) != bz) psx_mod_write_word(0x800933B0u, bz);
        if (psx_mod_read_word(0x800933B4u) != bo) psx_mod_write_word(0x800933B4u, bo);
        /* C82 (exe_patches c82 / TW): SPTW 0x800933BC = the special's yaw kick in the car-car response. Driver 1 uses 0x37
         * for every car; Driver 2 twistRateY / 2 per model (CHICAGO.LCF: cars 224, models 8 / 10 = 50, 9 = 120) ->
         * 0x37 x twistRateY / 224. CHI_C82_TW=0: Driver 1's 0x37. */
        {
            static int tw_on = -1;
            if (tw_on < 0) { const char* e = getenv("CHI_C82_TW"); tw_on = !(e && *e == '0'); }
            uint32_t tr = s_spc_cur == 8u || s_spc_cur == 10u ? 50u : (s_spc_cur == 9u ? 120u : 224u), ref = 224u;
            s_twst_spc_z = 0;
            {   /* the city's own values when the level ships them (.spt.bin; Chicago's equal this table) */
                int t2 = s_chi_night ? 1 : 0;
                const int32_t* q = s_spt[t2];
                if (s_spt_n[t2] >= 3u && q[0] == 0x31545053 && q[2] > 0)
                    for (int32_t i = 0; i < q[1] && 3u + 2u * (uint32_t)i + 1u < s_spt_n[t2]; i++)
                        if ((uint32_t)q[3 + 2 * i] == s_spc_cur) {
                            tr = (uint32_t)q[4 + 2 * i]; ref = (uint32_t)q[2];
                            uint32_t zi = 3u + 2u * (uint32_t)q[1];                 /* C165: the Z block (civ Z, n x Z) */
                            s_twst_spc_z = zi + 1u + (uint32_t)i < s_spt_n[t2] && q[zi] > 0 ? (int32_t)(((int64_t)q[zi + 1u + (uint32_t)i] * 1120 + q[zi] / 2) / q[zi]) : 0;
                            break;
                        }
            }
            s_twst_spc_y = (int32_t)((tr * 224u + ref / 2u) / (ref ? ref : 224u));   /* C165: in units of the 224 / 1120 reference (Z = 5 Y without a Z block) */
            uint32_t tw = tw_on ? (0x37u * tr + ref / 2u) / ref : 0u;
            if (psx_mod_read_word(0x800933BCu) != tw) psx_mod_write_word(0x800933BCu, tw);
            /* C87 (exe NOSE cave): Driver 2's damage-zone length for the special: lbody = colBox.vz / 2 -> the nose is scaled
             * to Driver 1's 260: SPLB = 260 x 4096 / (SPBZ / 2) (0 = Driver 1). CHI_C87_ZONES=0: off. */
            static int z_on = -1;
            if (z_on < 0) { const char* e = getenv("CHI_C87_ZONES"); z_on = !(e && *e == '0'); }
            uint32_t splb = (z_on && bz) ? (uint32_t)((2u * 260u * 4096u) / bz) : 0u;
            if (psx_mod_read_word(0x800933C0u) != splb) psx_mod_write_word(0x800933C0u, splb);
        }
        int32_t ob = (int32_t)(int16_t)bo, ex = bz ? (((int32_t)bz + (ob < 0 ? -ob : ob)) * 585 + 260) / 520 - 585 : 0;
        int32_t ey = bx ? ((int32_t)bx * 209 + 93) / 186 - 209 : 0;
        s_spc_reach = (ex > 0 ? ex : 0) + (ey > 0 ? ey : 0);
    }
    int ok = (mask >> (area & 31u)) & 1u;
    if (s_spc_blk) {                         /* R34 slot: resident everywhere; build once, re-upload if VRAM lost it */
        static uint32_t tick;
        if ((++tick & 63u) == 0u && !spc_slot_upload(s_spc_blk, 1)) {
            spc_slot_upload(s_spc_blk, 0);
            fprintf(stdout, "driver.chicago: C42 special %u slot re-uploaded\n", s_spc_cur);
        }
        ok = 1;
        area = 0x100u;                       /* one build per swap (s_spc_built_area reset by the swap) */
    }
    if (ok && s_spc_built_area != area) {    /* (re)build after a texture load: tpage / CLUT words of the area pages */
        uint32_t mm = s_spc_mem[s_spc_cur & 15u];
        uint32_t ml = mm + ((sizes[0] + 3u) & ~3u) + ((sizes[1] + 3u) & ~3u);
        psx_mod_write_word(0x800A11F8u + 20u, sizes[2] ? ml : 0u);  /* low[5] back */
        if (s_lvl_block)
            spd_write_row5(s_lvl_block, t, s_spc_cur);
        uint32_t n = spc_build_group(psx_mod_read_word(0x800A1AC4u), SPC_STRUCT, s_pbuf + 24u * SPC_BUF_IDX, SPC_BUF_MAX);
        s_spc_built_area = area;
        fprintf(stdout, "driver.chicago: C42 special %u group built (%u entries, area %u)\n", s_spc_cur, n, area);
    } else if (!ok && s_spc_built_area != 0xFFFFFFFEu) {   /* textures not loaded: hide group 5 */
        for (uint32_t f = 0; f < 0x38u; f += 8u) psx_mod_write_word(SPC_STRUCT + f, 0u);
        psx_mod_write_word(0x800A11F8u + 20u, 0u);                     /* no far (low) model either */
        s_spc_built_area = 0xFFFFFFFEu;
    }
    /* S1 follow-up (21.10., user: buses no longer appear when driving back into a bus area, fire trucks do in theirs): in
     * slot mode the loaded special spawned everywhere (1/16 of the civilians), so with ~22 cars one was nearly always on
     * the road and the swap to the area's special (only while no car uses model 5) never came. Like Driver 2's spool (the
     * special follows the loaded area): while another special is wanted, model 5 stops spawning; the ones on the road
     * drive off / despawn, then the swap loads the wanted one. */
    int pending = want && want != s_spc_cur && want != s_spc_unloadable;
    s_spc_valid = (uint32_t)(ok && !pending);
}

