/* driver_chicago_01_surface.c: part 1 of 15 of driver_chicago.c (C897).
 * #included by driver_chicago.c in this order, not compiled alone; it uses the statics of the parts before it.
 * Holds:
 *   - asset sets per Driver 2 city, beta disc check (C702), model table + empty model, mod memory layout (C297)
 *   - Driver 2's road surface lookup d2sf_* (C37), RoadInCell (C261), water (C236)
 *   - Chicago's lifting bridges: leaves, their drawing and tiles (C235), Driver 2 events (C240), depth bias (C481)
 ==== C897 end of the part header ==== */
/* M3 (Havana slot): each Driver 2 city has its own asset set: Chicago's in assets/, Havana's in assets/havana/ (built
 * with build_package CHI_HAVANA_DAY / _NIGHT). One set is loaded at a time (city_assets_load), the one of the city the
 * selector chose; every Driver 2 feature below reads the loaded set. */
#define ASSET_ROOT "mods/packages/driver.chicago/0.1.0/assets/"
static int c309_start(int32_t* x, int32_t* z, int32_t* rot);   /* C309 (#103, chicago/c309/c309_demo.c): a Driver 2 attract demo's start */
/* M3 / Q68 (user 68 B, 27.10.): every Driver 2 city is a virtual city run in Driver 1's CITY slot D2_SLOT_CITY (LA's 3).
 * A D2 city id (0 Chicago, 1 Havana, 2 Las Vegas, 3 Rio) is kept apart from the slot: asset set, slot sidecar, songs,
 * level variant codes and glows key on the id; only chicago_active() / the level entry know the slot. A later move to
 * an own CITY index changes D2_SLOT_CITY (and the exe tables), not the per-city code.
 * PS1 path (Milestone 8, host-only today): the choice is a host plugin decision (asset set from the package, level
 * table entry 3 rewritten). Guest-side it becomes one guest word (the variant code, already mirrored in VARIANT_WORD and
 * the replay header) read by a small exe routine at the level load that selects the level path / CD position and the
 * city's data block (sidecar tables in guest RAM) instead of the plugin. */
#define D2_SLOT_CITY 3u
enum { D2C_CHICAGO = 0, D2C_HAVANA = 1, D2C_VEGAS = 2, D2C_RIO = 3, D2C_N = 4,
       D2C_MP0 = 4, D2C_TRACK = 8, D2C_NSET = 9 };   /* #353 (chicago/m353/m353_maps.c): sets 4..7 = the MP maps, 8 = Rio Track */
#define M353_PAGE   90                                   /* #353: s_page of the MP page (u2 pages are 2.., C288 40..) */
#define M859_PAGE   91                                   /* C859 (#360): second page of the per-arena MP maps (CHI_C859) */
#define M353_VCODE  10u                                  /* #353: variant nibble 'an MP set, see the tape' */
static const struct { const char* name; const char* dir; const char* slot; const char* preview; uint32_t song_base, variant;
                      int glow; } s_d2c[D2C_NSET] = {
    { "Chicago",   "",        "chicago_slot.bin", "chicago_preview.bin",  8u, 1u, 2 },
    { "Havana",    "havana/", "slot.bin",         "preview.bin",         10u, 3u, 3 },
    { "Las Vegas", "vegas/",  "slot.bin",         "preview.bin",         12u, 6u, 4 },
    { "Rio",       "rio/",    "slot.bin",         "preview.bin",         14u, 8u, 5 },
    { "Chicago MP map",   "chicago_mp/", "slot.bin",  "preview.bin",  8u, 1u, 2 },   /* #353: parent's songs / variant / glow */
    { "Havana MP map",    "havana_mp/",  "slot.bin",  "preview.bin", 10u, 3u, 3 },
    { "Las Vegas MP map", "vegas_mp/",   "slot.bin",  "preview.bin", 12u, 6u, 4 },
    { "Rio MP map",       "rio_mp/",     "slot.bin",  "preview.bin", 14u, 8u, 5 },
    { "Rio Track",        "rio_mp/",     "track.bin", "preview.bin", 14u, 8u, 5 },
};
static int d2_parent(int id) { return id >= D2C_MP0 ? (id == D2C_TRACK ? D2C_RIO : id - D2C_MP0) : id; }   /* #353 */
static int m353_on(void);
static int s_assets_city = 0;                    /* the loaded asset set = D2 city id (assets/<dir>) */
static int s_have_city[D2C_NSET];                /* the package carries assets/<dir><slot> */
static int s_have_havana;                        /* the page-2 Havana row is live (Havana's set, or the debug override) */
static const char* apath(const char* name) {
    static char buf[4][192]; static int k;
    char* b = buf[k++ & 3];
    snprintf(b, sizeof buf[0], "%s%s%s", ASSET_ROOT, s_d2c[s_assets_city].dir, name);
    return b;
}
/* C702 (#252): the ONE runtime answer to 'is beta disc X present': the package sidecar assets/beta_discs.bin ("BETA" + u32
 * mask, beta_discs.py at Prepare; CHI_C702=1 package builds only); bit 1 = Driver beta V4.11, 2 = Euro Demo 43, 4 = Euro
 * Demo 44; no file = 0 (no beta disc / switch off). Beta rows (C704 / C705) grey out with a hint naming the disc when 0. */
int chi_beta_mask(void) {
    static int m = -1;
    if (m < 0) {
        unsigned char b[8];
        FILE* f = fopen(ASSET_ROOT "beta_discs.bin", "rb");
        m = 0;
        if (f) {
            if (fread(b, 1, 8, f) == 8 && memcmp(b, "BETA", 4) == 0)
                m = (int)(b[4] | (b[5] << 8) | (b[6] << 16) | ((unsigned)b[7] << 24));
            fclose(f);
        }
    }
    return m;
}
/* C702 (#252, user 27.11.): THE shared helper for beta content: 1 = the Mods 'Beta content' toggle is on AND its disc is
 * present. toggle = "beta-skies" (V4.11 or Euro Demo 43), "beta-cars" (any beta disc), "mission-garage" (no disc),
 * "beta-music" / "cut-cutscene" (V4.11). Toggles = options of the driver.chicago feature "beta-content" (build_package via
 * beta_discs.py, CHI_C702=1 packages only; a missing disc -> the option is 'unavailable' = greyed, reads false). */
int chi_beta_on(const char* toggle) {
    char v[16];
    int need = !strcmp(toggle, "beta-skies") ? 3 : !strcmp(toggle, "beta-cars") ? 7 :
               (!strcmp(toggle, "beta-music") || !strcmp(toggle, "cut-cutscene")) ? 1 : 0;
    if (need && !(chi_beta_mask() & need)) return 0;
    if (!psx_mod_option_value("driver.chicago", "beta-content", toggle, v, sizeof v)) return 0;
    return strcmp(v, "true") == 0 || strcmp(v, "1") == 0;
}
/* test switch CHI_D2_ROW_CITY=N (2 Las Vegas, 3 Rio; Polish / runner copies): page 2's Havana row loads D2 city N's set
 * (its rows are wired once the levels land); unset / 0 / 1 = Havana */
static int row_city_override(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_D2_ROW_CITY"); v = e ? atoi(e) : 0; if (v < 2 || v >= D2C_N) v = 0; }
    return v;
}

#define MODEL_TABLE_ADDR    0x80115600u   /* must match exe_patches.NEW_BASE (S4a: main RAM; the 8 KB mod block at
                                             0x9F000000 stays allocated so the other blocks keep their addresses) */
#define MODEL_TABLE_ENTRIES 2048u
/* C999 (Infrastructure #412, 31.12., a broken picture list on 'Havana: Plaza'): the model table
 * (900 entries used by our loops) is only filled as far as the level has models; the Driver 2 MP maps have 367 / 637 / 491 / 687 (Chicago, Havana, Las Vegas, Rio),
 * behind them stands what the memory held before. c236_flags clears bit 0x80 of the flags of all 900, c253_water_model takes the first 'water model' of 900 and
 * c235_gates sets a bit of model 1204: with an entry like 0x40F0EEEF or 0x00F12E11 that write goes into Extra draw's polygon memory (a link or a
 * length of the picture list broken; PSX_C852 lets these two through, their address part is a true one there), with others into the game's own
 * memory. CHI_C849 (0.4.0, not set since probe 78) covered the first loop only. The same garbage could be
 * drawn or be solid where a plug-in asks for a fixed model number (672 = Las Vegas' parked train, 1460 / 1238 foam, 1158 elevated train,
 * u2e2_model_ok) and could be taken for a streamed model by the area loader's loops: same check there. The runtime's net against such writes is
 * PSX_C999 (mod_runtime.cpp); g_psx_c999_step tells it that the game step runs. CHI_C999=1 (runtime, default OFF): an entry counts only below the level's own number of models (Driver 1's model block: number, then size + model each; model 0 stands 8 bytes behind the number) and only
 * as a word-aligned address in the 2 MB. PS1 (M8): the same comparison in the same loops. */
extern int g_psx_c999_step;                    /* mod_runtime.cpp: 1 = the physics part of the game step runs */
static int c999_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C999"); v = e && *e == '1'; } return v; }
static int c999_ram(uint32_t m) { return !(m & 3u) && ((m >> 24) == 0x80u || (m >> 24) == 0x00u) && (m & 0x00FFFFFFu) >= 0x10000u && (m & 0x00FFFFFFu) < 0x200000u; }
static uint32_t c999_count(void) {              /* entries that may be used: the level's number of models; not to be had = the whole table */
    uint32_t m = psx_mod_read_word(MODEL_TABLE_ADDR), n;
    if (!c999_on() || !c999_ram(m)) return MODEL_TABLE_ENTRIES;
    if (psx_mod_read_word(MODEL_TABLE_ADDR + 4u) != m + psx_mod_read_word(m - 4u) + 4u) return MODEL_TABLE_ENTRIES;     /* model 1 stands right behind model 0, else it is not the block (C604 hides the table deep in Havana's base) */
    n = psx_mod_read_word(m - 8u);
    return n && n <= MODEL_TABLE_ENTRIES ? n : MODEL_TABLE_ENTRIES;
}
static int c999_idx(uint32_t type) { return !c999_on() || type < c999_count(); }
static int c999_real(uint32_t type, uint32_t mdl) { return !c999_on() || (c999_ram(mdl) && type < c999_count()); }
#define CELL_OBJECTS_ADDR   0x9F002000u   /* must match exe_patches.CELL_OBJECTS_ADDR */
#define CELL_OBJECTS_BYTES  (512u * 1024u)
#define SEA_LEVEL_ADDR      0x80097888u   /* must match exe_patches.SEA_LEVEL_ADDR (S4a: RAM word gp+0x1118) */
#define S4_FLAG_ADDR        0x80097890u   /* S4a: gp+0x1120, exe cave S4C: 1 = cell objects on the heap when they fit */
#define CHI_SEA_LEVEL       (-1084)       /* y up: Chicago's water surface, convert.WATER_LEVEL below the street */
/* C84 (23.10.): since S4a the model table lives in main RAM (0x80115600), which the frontend and the FMV player use
 * outside a level: the vblank's table work (placeholders, spool redirect, carry release) wrote s_empty_model into the
 * FMV player's memory -> Undercover > New Game crashed in the intro FMV (jump to 0x9F079F08). The table is touched only
 * while a level runs: s_lvl_beat = the vblank of the last in-level hook call (MapHeight / FindSurface / DrawCarWheels /
 * far-car LOD / area texture queue / mission parse), within LVL_BEAT_MAX vblanks. */
static uint32_t s_vbl_n, s_lvl_beat, s_lvl_seen;
/* C616 (Infrastructure #384, user probe 56 F30: 'Rewind sometimes messes up and unloads stuff in memory'; CHI_C616=1, runtime, default OFF): host caches that
 * mirror guest state are re-derived after a rewind / state load. c616_new(&gen) = 1 once per load for each caller (the runtime counts loads).
 * CHI_C616_MASK (test aid, default all): 1 the area-load model carry, 2 the moving boats' / monorail's cell-list entries, 4 the lent surface pointer
 * and the rewritten surfaces, 8 the car pack and its sound rows. Host-only (M8: no rewind on the PS1). */
extern uint32_t psx_state_load_gen(void);
static int c616_part(int bit) {
    static int v = -1;
    if (v < 0) { const char *e = getenv("CHI_C616"), *m = getenv("CHI_C616_MASK"); v = e && *e == '1' ? (m && *m ? atoi(m) : 255) : 0; }
    return v & bit;
}
static int c616_new(uint32_t* gen, int bit) {
    if (!c616_part(bit)) return 0;
    uint32_t g = psx_state_load_gen();
    if (g == *gen) return 0;
    *gen = g;
    return 1;
}
#define LVL_BEAT() do { s_lvl_beat = s_vbl_n; s_lvl_seen = 1u; } while (0)
#define LVL_BEAT_MAX 30u
#define CITY_NOW            0x80096834u   /* 3 = Chicago */
#define MENU_ADDR           0x9F082110u   /* must match build_package.MENU_ADDR: row table 5 x 16 B */
#define MENU_LABELS         (MENU_ADDR + 0x50u)   /* 5 label pointers */
#define MENU_BYTES          0x200u  /* row table 9 x 16, list at +0xC0, strings at +0x180 */
#define CAR_TABLES_BYTES    0xC00u        /* C42E player zone rows: verts 4 x 300 at +0, polys 4 x 420 at +1200 */

#define AREA_LOADING_FLAG   0x800969E8u   /* set at 0x8003414C, cleared at 0x80033F50 */
#define CURRENT_AREA        0x800972C0u   /* written at 0x80034140 when a switch starts */
#define MODEL_SPOOL_BUFFER  0x80097238u   /* start of the area model / texture buffer */
#define MODEL_SPOOL_BYTES   0x40000u      /* generous: 63 blocks used by Chicago */

static uint32_t s_empty_model;
static uint32_t s_last_flag, s_last_area = 0xFFFFFFFFu;

/* The main_exe patches hard-code these addresses, so the blocks must be the
 * first mod-memory allocations, in this order. */
static int alloc_fixed(const char* what, uint32_t size, uint32_t align, uint32_t want) {
    uint32_t addr = psx_mod_alloc_guest_memory(size, align);
    if (addr != want) {
        fprintf(stderr, "driver.chicago: FATAL %s at 0x%08X, expected 0x%08X "
                        "(disable other mods that allocate guest memory)\n", what, addr, want);
        return 0;
    }
    fprintf(stdout, "driver.chicago: %s at 0x%08X (%u bytes)\n", what, addr, size);
    return 1;
}

/* An empty MODEL that every draw path survives. The group renderer gets a
 * table with one group that is always culled: its loop runs at least once
 * (0x80030B98), the plane has a zero normal and distance -1 (MAC1 = bk0 + L.V
 * < 0, 0x80030A5C). The ground-tile loops (0x80026FF0 / 0x80027098) decrement
 * the polygon count before testing it, so a model with no polygons runs away
 * (~1 MB of primitives over the kernel, then a fatal dispatch): the model has
 * one polygon of zeros on zero vertices, drawn as an invisible point. A tile
 * listed this frame can reach it when the area-switch guard redirects its
 * model between listing and drawing.
 *   +0x40 group table, +0x80 vertices / normals / collision, +0xA0 polygon */
static void make_empty_model(void) {
    uint32_t m = psx_mod_alloc_guest_memory(256u, 16u);
    if (!m) return;
    for (uint32_t o = 0; o < 256u; o += 4u)
        psx_mod_write_word(m + o, 0);
    psx_mod_write_word(m + 0x04, 0x0000FFFFu);            /* instance_number = -1 */
    psx_mod_write_word(m + 0x0C, 1u << 16);               /* 0 vertices, 1 polygon */
    psx_mod_write_word(m + 0x10, m + 0x80u);              /* vertices */
    psx_mod_write_word(m + 0x14, m + 0xA0u);              /* polygons */
    psx_mod_write_word(m + 0x18, m + 0x80u);              /* normals */
    psx_mod_write_word(m + 0x1C, m + 0x40u);              /* group table */
    psx_mod_write_word(m + 0x20, m + 0x80u);              /* collision (count 0) */
    psx_mod_write_word(m + 0x40, 1u | (24u << 16));       /* 1 group, 1 matrix of 24 bytes */
    psx_mod_write_word(m + 0x54, 0xFFFF0000u);            /* L33 = 0, bk0 = -1 */
    psx_mod_write_word(m + 0x58, 0xFFFFFFFFu);            /* bk1 = bk2 = -1 */
    psx_mod_write_word(m + 0x5C, (4u << 8) | 0x80000000u); /* 0 polygons, 1 sub-entry, sorted */
    psx_mod_write_word(m + 0x60, 4u << 24);               /* sub-entry: nothing to skip */
    s_empty_model = m;
}

static int s_sea_level;
static int s_menu;
static uint32_t s_car_tables;   /* C42E: player zone rows block (allocated when first needed; 0x9F082310 = FPS overlay) */
static void model_table_activate(void) {
    if (alloc_fixed("model table slot (unused since S4a)", MODEL_TABLE_ENTRIES * 4u, 16u, 0x9F000000u) &&
        alloc_fixed("cell object buffer", CELL_OBJECTS_BYTES, 16u, CELL_OBJECTS_ADDR)) {
        make_empty_model();
        /* the sea level the ground query adds for "sea" water cells (exe patch, C35);
         * 0 = Driver 1's own (other cities) */
        if (s_empty_model && alloc_fixed("flag block slot (sea level / Chicago flag: RAM words since S4a)", 16u, 16u, 0x9F082100u)) {
            psx_mod_write_word(SEA_LEVEL_ADDR, 0);
            s_sea_level = 1;
        }
        /* Take a Ride city menu with a 5th row (chicago-slot; FRONTEND patches in the package
         * point the menu's row table and label list here) */
        if (s_sea_level && alloc_fixed("city menu", MENU_BYTES, 16u, MENU_ADDR))
            s_menu = 1;

    }
}

/* C297 (Infrastructure #92, 10.11.; NOTES 'C297 mod-memory pool diet'): mod-memory pool diet. The 512 KB cell-object buffer at 0x9F002000 only
 * ever holds the running level's cell objects ((0x800AB050 + 0x80097350) x 16 B; every level in work/ <= 251 KB, the shipped
 * D2 cities <= 225 KB; on the heap for Driver 1 cities with S4). Its unused part now serves blocks that were pool blocks:
 * CHI_C297_TOP=1: blocks that live the whole session (C88's 24-slot cop array 46 KB, C274's chairs) are carved from its top;
 * CHI_C297_CARRY=1: C30's carry (live only during an area load; a 256 KB pool block) uses the space between the level's
 * objects (+ a 2 KB gap) and the top blocks, capacity <= 256 KB as before; CHI_C297_PACK=1: C157's two pack blocks are
 * sized to the biggest listed pack (were 40 + 32 KB). Each default ON since 10.11. (=0 off). Guard: a level whose objects reach the
 * top blocks is logged as 'no guest memory' (runner fails). Host-only like all mod memory (M8: the buffer is the S4 heap's
 * objects area; the same carving applies there). */
#define C297_CELL_END   (CELL_OBJECTS_ADDR + CELL_OBJECTS_BYTES)
#define C297_TOP_MAX    0xD400u        /* 53 KB (cop array 47,040 + Rio's 563 chairs 6,768): every LEV in work/ keeps carry room
                                          >= its spool buffer + 5 KB (tightest: old Rio variants, objects 257,232 + spool 204,800) */
static int c297_sw(const char* name, int* v) {          /* default ON since #92's window 10.11. (=0 off) */
    if (*v < 0) { const char* e = getenv(name); *v = !(e && *e == '0'); }
    return *v;
}
static int c297_top_on(void)   { static int v = -1; return c297_sw("CHI_C297_TOP", &v); }
static int c297_carry_on(void) { static int v = -1; return c297_sw("CHI_C297_CARRY", &v); }
static int c297_pack_on(void)  { static int v = -1; return c297_sw("CHI_C297_PACK", &v); }
static uint32_t s_c297_top;                                 /* bytes carved from the buffer's top */
static uint32_t c297_top_alloc(uint32_t size, const char* what) {
    size = (size + 15u) & ~15u;
    if (!c297_top_on() || !s_empty_model || s_c297_top + size > C297_TOP_MAX) return 0u;   /* s_empty_model: buffer is ours */
    s_c297_top += size;
    uint32_t a = C297_CELL_END - s_c297_top;
    for (uint32_t o = 0; o < size; o += 4u) psx_mod_write_word(a + o, 0u);
    fprintf(stdout, "driver.chicago: C297 %s at 0x%08X (%u B, top of the cell-object buffer, %u of %u B)\n", what, (unsigned)a,
            (unsigned)size, (unsigned)s_c297_top, (unsigned)C297_TOP_MAX);
    return a;
}
/* C297 TOP: the 8 KB block at 0x9F000000 (the model table's old place, unused since S4a; kept so the fixed blocks keep their
 * addresses) holds one 8 KB block (C227's level low model) */
static uint32_t c297_slot_alloc(uint32_t size, const char* what) {
    static uint32_t used;
    size = (size + 15u) & ~15u;
    if (!c297_top_on() || !s_empty_model || used + size > MODEL_TABLE_ENTRIES * 4u) return 0u;
    uint32_t a = 0x9F000000u + used;
    used += size;
    for (uint32_t o = 0; o < size; o += 4u) psx_mod_write_word(a + o, 0u);
    fprintf(stdout, "driver.chicago: C297 %s at 0x%08X (%u B, the old model-table slot)\n", what, (unsigned)a, (unsigned)size);
    return a;
}
/* the end of the running level's cell objects in the mod buffer (0 = they are on the heap) */
static uint32_t c297_cell_end(void) {
    if (psx_mod_read_word(0x80097108u) != CELL_OBJECTS_ADDR) return 0u;
    uint32_t n = psx_mod_read_word(0x800AB050u) + psx_mod_read_word(0x80097350u);
    if (n > CELL_OBJECTS_BYTES / 16u) n = CELL_OBJECTS_BYTES / 16u;
    return CELL_OBJECTS_ADDR + 16u * n;
}
static void c297_guard(void) {                              /* once per level layout (vblank) */
    static uint32_t last;
    if (!s_c297_top && !c297_carry_on()) return;
    uint32_t e = c297_cell_end(), top = C297_CELL_END - s_c297_top;
    if (!e || e == last) return;
    last = e;
    fprintf(stdout, "driver.chicago: C297 cell objects %u B (to 0x%08X), top blocks from 0x%08X: %u B between\n",
            (unsigned)(e - CELL_OBJECTS_ADDR), (unsigned)e, (unsigned)top, (unsigned)(e < top ? top - e : 0u));
    if (e > top)
        fprintf(stdout, "driver.chicago: C297 FATAL the level's cell objects reach the top blocks: no guest memory for them\n");
}

/* --- Height-aware road surface selection (C16/C17) ---------------------------
 * Driver 1's road-map lookup (0x8001EEB4) takes the FIRST ROADSURF polygon that
 * contains the wheel point (2D test, no height). Chicago's converter writes
 * surfaces with several full-cell planes at different heights (trench under a
 * bridge, street under a deck, ground on a trench wall, lane beside a ramp) and
 * marks them with SURFACEINFO.info = 1. Each vblank this moves, for the 3x3
 * cells around the player, the plane whose height is nearest the car into slot
 * 0, so the unchanged engine loop picks it. The exe has no spare words for a
 * height-aware loop and the recomp rejects code outside its image (C22).
 * Addresses from the lookup's disassembly (NOTES.md): road map header
 * 0x8009E714 {width, height, unitXMid, unitZMid}; 4 region tables 0x8009D8F4
 * (60 x 60 cells, 4 bytes per cell, 240 per row) in a 120-cell ring, quadrant
 * parity at 0x80097374; surface pointers 0x8009D904 (type < 900); player
 * position 0x8009B0BC (x, y up, z), car centre ~160 above its ground. */
#define RM_HEADER     0x8009E714u
#define RM_TABLES     0x8009D8F4u
#define RM_PARITY     0x80097374u
#define SURF_PTRS     0x8009D904u
#define PLAYER_POS    0x8009B0BCu
#define SIPOLY_BYTES  52u
#define CAR_CENTRE    160

static int32_t rd32(uint32_t a) { return (int32_t)psx_mod_read_word(a); }
static int32_t rd16(uint32_t a) {
    uint32_t w = psx_mod_read_word(a & ~3u);
    return (int16_t)((a & 2u) ? (w >> 16) : (w & 0xFFFFu));
}

/* The road-map word of the cell under world (x, z) and the point's coordinates
 * local to that cell (rotation 0), exactly as 0x8001EF00..0x8001F02C does it. */
static uint32_t road_cell(int32_t x, int32_t z, int32_t* px, int32_t* pz) {
    int32_t w = rd32(RM_HEADER), h = rd32(RM_HEADER + 4u);
    int32_t sx = x + rd32(RM_HEADER + 8u), sz = rd32(RM_HEADER + 12u) + 750 - z;
    if (sx < 0 || sz < 0 || w <= 0 || h <= 0)
        return 0;
    int32_t col = sx / 1500, row = sz / 1500;
    if (col >= w || row >= h)
        return 0;
    *px = sx - col * 1500 - 750;
    *pz = -(sz - row * 1500 - 750);
    int32_t ca = (col & 0x7F) + ((col & ~0x7F) >> 4);
    int32_t ra = (row & 0x7F) + ((row & ~0x7F) >> 4);
    if (ca >= 120) ca -= 120;
    if (ra >= 120) ra -= 120;
    int32_t q = 0, par = rd32(RM_PARITY) & 1;
    if (ca >= 60) { ca -= 60; q = 1; }
    if (ra >= 60) { ra -= 60; if (!par) q += 2; }
    else if (par) q += 2;
    uint32_t table = psx_mod_read_word(RM_TABLES + 4u * (uint32_t)q);
    if ((table & 0x1FFFFFFFu) < 0x10000u || (table & 0x1FFFFFFFu) >= 0x200000u)
        return 0;
    return psx_mod_read_word(table + 4u * (uint32_t)ca + 240u * (uint32_t)ra);
}

static int chicago_active(void);
/* C37 phase 1 (Infrastructure 17.10., user's Option B): Driver 2's own road surface for Driver 2 cities.
 * assets/d2_surface.bin (d2surf_asset.py, CHI_D2_SURF=1 at package time) holds Driver 2's per-region surface blocks.
 * At the entry of MapHeight (0x8001F5B0) and FindSurfaceD2 (0x8001EEB4) (game.toml mod_function_entry_funcs) this hook
 * looks the query point up exactly as Driver 2 does (dr2roads.c sdGetCell: level list by the wheel's height, BSP,
 * sdHeightOnPlane) and writes that plane, re-expressed in the cell's rotated local coordinates, into polygon 0 of the
 * cell's ROADSURF surface with a full-cell footprint; the unchanged engine loop then takes it as its first hit (height
 * and the normal for the car's tilt). Cells without a surface or Driver 2 sea keep Driver 1's answer (the surface's
 * own polygon 0 is restored). The vblank plane selector is off while this is active. Host-only (Milestone 8 list:
 * phase 2 = the same lookup as guest code in dead space + per-region blocks streamed with the region spool). */
#define MAPHEIGHT_FN   0x8001F5B0u
#define FINDSURF_FN    0x8001EEB4u
static uint32_t s_d2sf_scratch;
static int s_d2sf_stage = 99;                 /* mod memory: one SURFACEINFO + one SIPOLY (60 bytes) */
#define D2SF_SCRATCH   s_d2sf_scratch
static uint8_t* s_d2sf;                       /* the asset */
static long s_d2sf_size;
static int32_t s_d2sf_across, s_d2sf_halfx, s_d2sf_halfz, s_d2sf_scale, s_d2sf_offx, s_d2sf_offz;
static int32_t s_d2sf_nreg, s_d2sf_ncurve;
static const uint8_t* s_d2sf_regbuf[4096];
static int32_t s_d2sf_reglen[4096];
static const int32_t* s_d2sf_curves;
static uint8_t s_d2sf_saved[900][52];
static uint8_t s_d2sf_isaved[900], s_d2sf_dirty[900];
static int16_t s_d2sf_cos[4096], s_d2sf_sin[4096];   /* filled at load (the BSP walk ran libm per node) */

static int32_t le32(const uint8_t* p) { return (int32_t)((uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24); }
static int16_t le16(const uint8_t* p) { return (int16_t)((uint16_t)p[0] | (uint16_t)p[1] << 8); }

static void d2sf_load(void) {
    if (s_d2sf)
        return;
    FILE* f = fopen(apath("d2_surface.bin"), "rb");
    if (!f)
        return;
    fseek(f, 0, SEEK_END);
    s_d2sf_size = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t* b = (uint8_t*)malloc((size_t)s_d2sf_size);
    if (!b || fread(b, 1, (size_t)s_d2sf_size, f) != (size_t)s_d2sf_size || memcmp(b, "D2SF", 4) != 0) {
        free(b); fclose(f); return;
    }
    fclose(f);
    /* #167 C464 (5): the header's counts must fit the file (a truncated / foreign d2_surface.bin overread the host buffer);
     * every shipped asset passes, so valid files behave exactly as before. */
    if (s_d2sf_size < 40 || le32(b + 32) < 0 || le32(b + 32) > 4096 || le32(b + 36) < 0 || le32(b + 36) > 65536 ||
        40 + 12 * (long)le32(b + 32) + 16 * (long)le32(b + 36) > s_d2sf_size) {
        fprintf(stdout, "driver.chicago: C464 d2_surface.bin rejected (size %ld, regions %d, curves %d): Driver 1's surfaces\n",
                s_d2sf_size, s_d2sf_size >= 40 ? (int)le32(b + 32) : -1, s_d2sf_size >= 40 ? (int)le32(b + 36) : -1);
        fflush(stdout);
        free(b); return;
    }
    s_d2sf_across = le32(b + 8); s_d2sf_halfx = le32(b + 12); s_d2sf_halfz = le32(b + 16);
    s_d2sf_scale = le32(b + 20); s_d2sf_offx = le32(b + 24); s_d2sf_offz = le32(b + 28);
    s_d2sf_nreg = le32(b + 32); s_d2sf_ncurve = le32(b + 36);
    for (int32_t i = 0; i < s_d2sf_nreg; i++) {
        int32_t idx = le32(b + 40 + 12 * i), off = le32(b + 44 + 12 * i), len = le32(b + 48 + 12 * i);
        if (idx >= 0 && idx < 4096 && off > 0 && len >= 0 && off + len <= s_d2sf_size) { s_d2sf_regbuf[idx] = b + off; s_d2sf_reglen[idx] = len; }
    }
    s_d2sf_curves = (const int32_t*)(b + 40 + 12 * s_d2sf_nreg);
    for (int a = 0; a < 4096; a++) {
        s_d2sf_cos[a] = (int16_t)lround(4096.0 * cos((double)a * 6.283185307179586 / 4096.0));
        s_d2sf_sin[a] = (int16_t)lround(4096.0 * sin((double)a * 6.283185307179586 / 4096.0));
    }
    if (!s_d2sf_scratch) s_d2sf_scratch = psx_mod_alloc_guest_memory(64u, 16u);
    if (!s_d2sf_scratch) { free(b); return; }
    s_d2sf = b;
    fprintf(stdout, "driver.chicago: C37 Driver 2 surface lookup on (%d regions, %ld bytes)\n", (int)s_d2sf_nreg, s_d2sf_size);
}

/* M3: another city's asset set: drop the loaded surface asset (d2sf_load reads the new one on its next call) and the
 * saved Driver 1 surface records (they belong to the previous city's level) */
static void d2sf_unload(void) {
    free(s_d2sf); s_d2sf = NULL; s_d2sf_size = 0; s_d2sf_nreg = 0;
    memset(s_d2sf_regbuf, 0, sizeof s_d2sf_regbuf); memset(s_d2sf_reglen, 0, sizeof s_d2sf_reglen);
    memset(s_d2sf_isaved, 0, sizeof s_d2sf_isaved); memset(s_d2sf_dirty, 0, sizeof s_d2sf_dirty);
}

static int32_t d2sf_rcos(int32_t a) { return s_d2sf_cos[a & 4095]; }
static int32_t d2sf_rsin(int32_t a) { return s_d2sf_sin[a & 4095]; }
static int32_t sbits32(uint32_t v, int lo, int n) {
    int32_t x = (int32_t)((v >> lo) & ((1u << n) - 1u));
    return (x & (1 << (n - 1))) ? x - (1 << n) : x;
}

/* sdGetCell for a Driver 2 point (x, z, y down): plane record pointer (12 bytes) or NULL (sea / no data) */
static const uint8_t* d2sf_cell(int32_t x, int32_t z, int32_t vy) {
    int32_t cx = x - 512, cz = z - 512;
    int32_t rx = (cx + s_d2sf_halfx) >> 16, rz = (cz + s_d2sf_halfz) >> 16;
    if (rx < 0 || rz < 0 || rx >= s_d2sf_across) return NULL;
    int32_t ridx = rz * s_d2sf_across + rx;
    if (ridx < 0 || ridx >= 4096 || !s_d2sf_regbuf[ridx]) return NULL;
    const uint8_t* buf = s_d2sf_regbuf[ridx];
    int32_t len = s_d2sf_reglen[ridx];
    if (le16(buf) != 2) return NULL;
    uint32_t po = (uint16_t)le16(buf + 2), lo = (uint16_t)le16(buf + 4), no = (uint16_t)le16(buf + 6);
    int32_t lx = cx & 1023, ly = cz & 1023;
    uint32_t so = 8u + 2u * (uint32_t)(((cx >> 10) & 63) + ((cz >> 10) & 63) * 64);
    if (so + 2 > (uint32_t)len) return NULL;
    int32_t s = le16(buf + so);
    if (s == -1) return NULL;
    uint32_t sp = 0;                            /* byte offset of the current 'surface' short when inside a list */
    int inlist = 0;
    if ((s & 0x6000) == 0x2000) {
        sp = lo + 2u * (uint32_t)(s & 0x1FFF);
        for (int k = 0; k < 16; k++) {
            if (sp + 4 > (uint32_t)len) return NULL;
            int32_t thr = le16(buf + sp);
            if (-256 - vy > thr) { sp += 4; if (le16(buf + sp) == -0x8000) break; }
            else break;
        }
        sp += 2;
        inlist = 1;
        s = le16(buf + sp);
    }
    for (int guard = 0; guard < 8 && (s & 0x4000); guard++) {
        uint32_t np = no + 4u * (uint32_t)(s & 0x3FFF);
        for (int k = 0; k < 64; k++) {
            if (np + 4 > (uint32_t)len) return NULL;
            uint32_t v = (uint32_t)le32(buf + np);
            if ((int32_t)v >= 0) break;
            int32_t angle = sbits32(v, 0, 11), dist = sbits32(v, 11, 12), off = sbits32(v, 23, 8);
            int32_t dot = ly * d2sf_rcos(angle) - lx * d2sf_rsin(angle);
            np += (dot < dist * 4096) ? 4u : 4u * (uint32_t)off;
        }
        int32_t r = le16(buf + np);
        if (r == 0x7FFF) {
            if (!inlist) return NULL;
            sp += 4;                            /* next level of the list */
            if (sp + 2 > (uint32_t)len) return NULL;
            s = le16(buf + sp);
            continue;
        }
        s = r;
    }
    if (s < 0) return NULL;
    uint32_t pp = po + 12u * (uint32_t)s;
    if (pp + 12 > (uint32_t)len || le32(buf + pp) == -1) return NULL;
    return buf + pp;
}

/* ---- C261 (Infrastructure #69 08.11.): Driver 2's own RoadInCell for the C129 core's PingIn ---------------------------
 * REDRIVER2 dr2roads.c RoadInCell + FindRoadInBSP on the same surface asset: the 1024-cell's entry; a 'has road' entry
 * (0x8000) is searched (level list from its first entry, or the cell entry itself) for the first road plane (surface >= 32;
 * a BSP entry: FindRoadInBSP = depth-first, left child first, the first road leaf), a plain plane entry (no 0xE000 bits)
 * is taken as it is; the answer is the plane's surface - 32 (straight, 0x4000 | curve, 0x2000 | junction) or -1. Before
 * C261 the core used a geometric test on the straights' / curves' lane rectangles (d2civ_ctrl.cpp c129_road_in_cell), which
 * missed 8-11 % of Driver 2's ping-in cells and added cells Driver 2 never pings in (devtools/c261_lanes.py offline). Host-only
 * like the surface asset (M8: RoadMapDataRegions of the 4 loaded regions in guest RAM, as Driver 2). */
static const uint8_t* s_c261_pl;      /* C285: the road plane c261_road_in_cell found last (NULL = none) */
static int32_t c261_bsp_road(const uint8_t* buf, int32_t len, uint32_t po, uint32_t np, int depth) {
    for (int guard = 0; guard < 256 && depth < 48; guard++) {
        if (np + 4u > (uint32_t)len) return -1;
        int32_t v = le32(buf + np);
        if (v > -1) {                                   /* leaf: base += value; road or NULL */
            if (v == 0x7FFF) return -1;
            uint32_t pp = po + 12u * (uint32_t)v;
            if (pp + 12u > (uint32_t)len || le32(buf + pp) == -1) return -1;
            int32_t s = le16(buf + pp);
            if (s >= 32) s_c261_pl = buf + pp;
            return s >= 32 ? s : -1;
        }
        int32_t r = c261_bsp_road(buf, len, po, np + 4u, depth + 1);   /* FindRoadInBSP(node + 1, base) */
        if (r >= 0) return r;
        np = (uint32_t)((int32_t)np + 4 * sbits32((uint32_t)v, 23, 8));  /* node += node->n.offset */
    }
    return -1;
}
static int c261_road_in_cell(int x, int z) {
    s_c261_pl = NULL;
    d2sf_load();
    if (!s_d2sf) return -1;
    int32_t cx = x - 512, cz = z - 512;
    int32_t rx = (cx + s_d2sf_halfx) >> 16, rz = (cz + s_d2sf_halfz) >> 16;
    if (rx < 0 || rz < 0 || rx >= s_d2sf_across) return -1;
    int32_t ridx = rz * s_d2sf_across + rx;
    if (ridx < 0 || ridx >= 4096 || !s_d2sf_regbuf[ridx]) return -1;
    const uint8_t* buf = s_d2sf_regbuf[ridx];
    int32_t len = s_d2sf_reglen[ridx];
    if (le16(buf) != 2) return -1;
    uint32_t po = (uint16_t)le16(buf + 2), lo = (uint16_t)le16(buf + 4), no = (uint16_t)le16(buf + 6);
    uint32_t so = 8u + 2u * (uint32_t)(((cx >> 10) & 63) + ((cz >> 10) & 63) * 64);
    if (so + 2u > (uint32_t)len) return -1;
    uint16_t e = (uint16_t)le16(buf + so);
    if (e == 0xFFFFu) return -1;
    int32_t s = -1;
    if (e & 0x8000u) {
        uint32_t p = (e & 0x6000u) == 0x2000u ? lo + 2u * ((e & 0x1FFFu) + 1u) : so;
        for (int k = 0; k < 32; k++, p += 4u) {        /* check += 2 */
            if (p + 2u > (uint32_t)len) return -1;
            uint16_t c = (uint16_t)le16(buf + p);
            if (c & 0x4000u) {
                s = c261_bsp_road(buf, len, po, no + 4u * (c & 0x3FFFu), 0);
                if (s >= 0) break;
            } else {
                uint32_t pp = po + 12u * c;
                if (pp + 12u <= (uint32_t)len && le32(buf + pp) != -1 && le16(buf + pp) >= 32) { s = le16(buf + pp); s_c261_pl = buf + pp; break; }
            }
        }
    } else if (!(e & 0xE000u)) {
        uint32_t pp = po + 12u * e;
        if (pp + 12u <= (uint32_t)len && le32(buf + pp) != -1) { s = le16(buf + pp); s_c261_pl = buf + pp; }
    }
    if (s < 32) s_c261_pl = NULL;
    return s >= 32 ? s - 32 : -1;
}
static int c261_on(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C261"); on = !(e && *e == '0'); }   /* default ON since #69's tests (08.11.); =0 off */
    return on;
}
/* C361 (Infrastructure #117, user probe 48 snapshot 163406 Rio: 'a destroyed police car keeps its siren instead of winding
 * down'): Driver 1's pursuit handler FUN_80065424 wrecks a cop at damage >= 18001 like Driver 2's CopControl1 (cop_ai.c:
 * totalDamage > 27000 -> ai.p.dying): record state 4 -> 2, +2 = 1, +5 (cop slot) 0, +0xD 'dying' = 1; Driver 1's state-2
 * handler FUN_80017DE8 then counts +0xD up every frame (to 125) and the siren voice code 0x8004CC54 winds the siren down
 * on it (pitch 0x1000 - 48 d, volume - 30 d, off at 80 = gamesnd.c DoDopplerSFX: pitch 4096 - 48 dying, off at 75). C261's
 * re-adoption took the wrecked cop (state 2) as Driver 2 traffic (state 10) within 16 frames: the counter froze (user dump:
 * 5) and the siren played on. Records with +0xD != 0 now stay Driver 1's (Driver 2 never makes a dying cop traffic again).
 * CHI_C361 runtime, default ON since #117's window 11.11.; =0 off. Host-only (M8: the C261 adoption is host-side anyway). */
static uint32_t s_c361_kept;
static int c361_on(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C361"); on = !(e && *e == '0'); }   /* default ON since #117's window (11.11.); =0 off */
    return on;
}

static int32_t d2sf_height(const uint8_t* pl, int32_t x, int32_t z) {
    int32_t surf = le16(pl), a = le16(pl + 2), b = le16(pl + 4), c = le16(pl + 6), d = le32(pl + 8);
    if (((d >> 1) ^ d) & 0x40000000) return d ^ 0x40000000;
    if ((surf & 0xE000) == 0x4000 && b == 0 && s_d2sf_curves) {
        int32_t k = (surf & 0x1FFF) - 32;
        if (k >= 0 && k < s_d2sf_ncurve) {
            const int32_t* cv = s_d2sf_curves + 4 * k;
            int32_t ang = (int32_t)lround(atan2((double)(cv[1] - z), (double)(cv[0] - x)) * 4096.0 / 6.283185307179586) & 0xFFF;
            return (cv[2] * ((ang + 2048) & 0xFFF)) / 4096 - cv[3];
        }
    }
    if (b) {
        if (b == 0x4000) return -d;
        int64_t lx = (int64_t)a * (((x - 512) & 0xFFFF) + 512), ly = (int64_t)c * (((z - 512) & 0xFFFF) + 512);
        return -d - (int32_t)((lx + ly) / b);
    }
    return 0;
}

/* C387 (Infrastructure #110 12.11., user: "on that one bridge the cars get teleported up"): a Driver 2 plane's height uses
 * REGION-local coordinates ((x - 512) & 0xFFFF): evaluated more than a few units outside the query point's 65536-unit region
 * (C37's smoothing samples +-R / +-R/2, the +32 finite differences) the coordinate wraps and the 'extension' is off by
 * a x 65536 / b (Chicago ramp at D2 x -130560: 8192 D2) -> MapHeight / FindSurfaceD2 answered up to ~1800 D1 above the road
 * at the ramp top; Driver 1's StepOneCar lifted the car by that (any depth) = the launch. Driver 2 itself evaluates a plane
 * only at the query point. This continues the plane from the query point (x0, z0) linearly (planes are linear), the way the
 * plane runs inside its region; a curve plane (height = gradient x angle around its centre) likewise wraps at angle 2048
 * (Chicago (-118272, -560640): +4042 D2 at 512) and is continued by the unwrapped angle difference. Flat / special planes
 * unchanged. CHI_C387=0 off (default ON since #110's window 12.11.). */
static int c387_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C387"); v = !(e && *e == '0'); }   /* default ON since #110's window 12.11. */
    return v;
}
static int c796_boat_plane(const uint8_t* pl);   /* C796 (#307, chicago/u2/u2_c789.c): Rio's boat deck / stern-ramp plane (CHI_C796) */
static int32_t d2sf_height_from(const uint8_t* pl, int32_t x0, int32_t z0, int32_t x, int32_t z) {
    int32_t surf = le16(pl), a = le16(pl + 2), b = le16(pl + 4), c = le16(pl + 6), d = le32(pl + 8);
    if (b && (((d >> 1) ^ d) & 0x40000000) && c796_boat_plane(pl))   /* C796: the boat plane's height is direct (#89 r4); its */
        return (d ^ 0x40000000) - (int32_t)(((int64_t)a * (x - x0) + (int64_t)c * (z - z0)) / b);   /* slope = a / b / c */
    if (c387_on() && !(((d >> 1) ^ d) & 0x40000000) && (surf & 0xE000) == 0x4000 && b == 0 && s_d2sf_curves) {
        int32_t k = (surf & 0x1FFF) - 32;              /* a curve: its angle continued from (x0, z0) (no 2048 wrap) */
        if (k >= 0 && k < s_d2sf_ncurve) {
            const int32_t* cv = s_d2sf_curves + 4 * k;
            int32_t a0 = (int32_t)lround(atan2((double)(cv[1] - z0), (double)(cv[0] - x0)) * 4096.0 / 6.283185307179586) & 0xFFF;
            int32_t a1 = (int32_t)lround(atan2((double)(cv[1] - z), (double)(cv[0] - x)) * 4096.0 / 6.283185307179586) & 0xFFF;
            int32_t da = ((a1 - a0 + 2048) & 0xFFF) - 2048;
            return d2sf_height(pl, x0, z0) + (int32_t)(((int64_t)cv[2] * da) / 4096);
        }
    }
    if (!c387_on() || (((d >> 1) ^ d) & 0x40000000) || ((surf & 0xE000) == 0x4000 && b == 0) || !b || b == 0x4000)
        return d2sf_height(pl, x, z);
    int64_t lx = (int64_t)a * (((x0 - 512) & 0xFFFF) + 512 + (x - x0)), ly = (int64_t)c * (((z0 - 512) & 0xFFFF) + 512 + (z - z0));
    return -d - (int32_t)((lx + ly) / b);
}

/* entry hook for MapHeight / FindSurfaceD2: a0 = the query position (x, y down, z) */
extern uint8_t* g_psx_ram;
static inline uint32_t fr32u(uint32_t a) {
    if ((a & 0x1FFFFFFFu) >= 0x200000u) return psx_mod_read_word(a);   /* scratchpad / mod memory */
    uint32_t v; memcpy(&v, g_psx_ram + (a & 0x1FFFFCu), 4); return v;
}
static inline int32_t fr32(uint32_t a) { return (int32_t)fr32u(a); }
static inline int32_t fr16(uint32_t a) {
    if ((a & 0x1FFFFFFFu) >= 0x200000u) return (int16_t)psx_mod_read_half(a);
    int16_t v; memcpy(&v, g_psx_ram + (a & 0x1FFFFEu), 2); return v;
}
/* road_cell with direct RAM reads (the hook runs for every MapHeight / FindSurfaceD2 call) */
static uint32_t road_cell_fast(int32_t x, int32_t z) {
    int32_t w = fr32(RM_HEADER), h = fr32(RM_HEADER + 4u);
    int32_t sx = x + fr32(RM_HEADER + 8u), sz = fr32(RM_HEADER + 12u) + 750 - z;
    if (sx < 0 || sz < 0 || w <= 0 || h <= 0) return 0;
    int32_t col = sx / 1500, row = sz / 1500;
    if (col >= w || row >= h) return 0;
    int32_t ca = (col & 0x7F) + ((col & ~0x7F) >> 4), ra = (row & 0x7F) + ((row & ~0x7F) >> 4);
    if (ca >= 120) ca -= 120;
    if (ra >= 120) ra -= 120;
    int32_t q = 0, par = fr32(RM_PARITY) & 1;
    if (ca >= 60) { ca -= 60; q = 1; }
    if (ra >= 60) { ra -= 60; if (!par) q += 2; }
    else if (par) q += 2;
    uint32_t table = fr32u(RM_TABLES + 4u * (uint32_t)q);
    if ((table & 0x1FFFFFFFu) < 0x10000u || (table & 0x1FFFFFFFu) >= 0x200000u) return 0;
    return fr32u(table + 4u * (uint32_t)ca + 240u * (uint32_t)ra);
}
static void d2sf_entry_inner(struct CPUState* cpu, uint32_t address);
static int c876_on(void);                                                   /* C876 (#371), chicago/c876/c876_faults.c */
static int c876_fallen(void);
static int c876_entry(struct CPUState* cpu, uint32_t address);
static int c876_lowered(const uint8_t* pl);
static int32_t c876_cam_y(int32_t oy);
/* ---- C236 (Infrastructure #60 07.11., Q94): Driver 2's water in the Driver 2 cities ----------------------------------
 * REDRIVER2 wheelforces.c AddWheelForcesDriver1: a wheel whose plane is SURF_WATER (6) / SURF_DEEPWATER (9) gets surface |1
 * and, while it touches, an extra force -75 x the car's linear velocity (x / z) next to the -12 x v every wheel gets;
 * main.c UpdatePlayerInformation: 4 touching water wheels -> totalDamage += MaxPlayerDamage / 80 per frame (clamped);
 * water wheels without contact while the car is below -1000 -> gDieWithFade (GameLevel <= 1 = Chicago / Havana: all 4
 * wheels, else any), 16 frames later the game-over pause (CheckForPause); dr2roads.c sdGetCell: no surface = sea_plane
 * {SURF_DEEPWATER, 0, 16384, 0, 2048} (the car falls 2048). Driver 1's drowning (sea ground, sinking, countdown, DROWN_EDGE)
 * is off in these cities: the water models' shape flag 0x80 is cleared while the level runs (FindSurfaceD2's sea branch and
 * DrawCar's drowning check read it). Engine side in Driver 1's own StepOneCar: the -12 x v terms live in its frame
 * (sp + 0x12C x, sp + 0x134 z, from the car-locals velocity sp + 0x40 / 0x48) and are read only after the wheel's
 * FindSurfaceD2 call (ra 0x8001E488, car s5, wheel s7): the entry hook writes -87 x v for a water wheel, -12 x v otherwise.
 * CHI_C236 (runtime, default ON; =0 = Driver 1's drowning). Driver 1 cities: nothing changes. */
static const uint8_t c236_sea[12] = { 9, 0, 0, 0, 0x00, 0x40, 0, 0, 0x00, 0x08, 0, 0 };   /* {9, 0, 16384, 0, 2048} */
static int c236_switch(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C236"); on = !(e && *e == '0'); }   /* default ON (tested 07.11.) */
    return on;
}
static int c236_active(void) { return c236_switch() && s_d2sf && chicago_active(); }
static uint8_t s_c236_wet[20];                /* per car slot: bit k = wheel k's plane was water at its last query */
static int c861_now(void);                    /* C861 (#370) NO DROWNING cheat in effect (chicago/c861/c861_nodrown.c) */
static int c236_water_type(uint32_t type) {   /* a Driver 1 water cell type (model flags2 0x4000: the converter's water) */
    if (type >= 900u) return 0;
    uint32_t mdl = psx_mod_read_word(MODEL_TABLE_ADDR + 4u * type);
    return mdl && (psx_mod_read_half(mdl + 2u) & 0x4000u);
}
/* Driver 2's plane for a Driver 1 point (D2 units in *x2 / *z2 / *vy2), NULL = Driver 2 has none */
static const uint8_t* c236_d2_plane(int32_t x, int32_t y, int32_t z, int32_t* x2, int32_t* z2, int32_t* vy2) {
    *x2 = (int32_t)(((int64_t)(x - s_d2sf_offx) << 16) / s_d2sf_scale);
    *z2 = (int32_t)(((int64_t)(z - s_d2sf_offz) << 16) / s_d2sf_scale);
    *vy2 = (int32_t)(((int64_t)y << 16) / s_d2sf_scale);
    return d2sf_cell(*x2, *z2, *vy2);
}
/* ---- C235 (Infrastructure #60 07.11.): Driver 2's Chicago lifting bridges ---------------------------------------------
 * REDRIVER2 event.c: LiftingBridges[] (8 entries; pivots p0 / p2, leaves meet at p1; 'count' crossings along the other
 * axis share one timer), SetUpEvents (2 events per entry = leaf n*2 / n*2+1, timer = (Random2(0) >> (n & 31) & 255) * 32
 * % 8000; Random2(0) at the level setup = RAND(0) >> 8 & 0xFFFF = 0x6EF3), StepEvents (timer++ % 8000 every game frame),
 * GetBridgeRotation (0..1000 up, held to 1600, down to 2600, rest of the 8000-frame loop down; max 800 / 4096 = 70 deg;
 * leaf 1 negative), EventSurface (planes with surface 16 + leaf: tilted plane through the pivot, sea plane beyond the
 * leaf's projected end and under a raised leaf), dr2roads.c sdGetCell -> EventSurface. Our timer = (offset + the game
 * frame counter 0x800970D8) % 8000: the same in a replay / rewind. Drawing: see c235_draw_* (the leaves' cell objects,
 * D2 event levels 0..15, sit lowered in our cells). CHI_C235 (runtime, default ON; =0 = fixed down). Chicago only. */
static const int32_t c235_tab[8][4] = {        /* p0, p1, p2, axis (1 = pivot x / rotate about Z (flags 0x21), 0 = pivot z) */
    { -182784, -175616, -168448, 1 }, { -312832, -305664, -298496, 1 }, { -311808, -304640, -297472, 1 },
    { -256512, -249344, -242176, 1 }, { -262656, -255488, -248320, 1 }, { 170496, 177664, 184832, 0 },
    { -12800, -5632, 1536, 0 },       { -6656, 512, 7680, 0 } };
static int c253_on(void);                      /* C253 (below) */
static int c235_switch(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C235"); on = !(e && *e == '0'); }   /* default ON (tested 07.11.) */
    return on;
}
static int c235_active(void) { return c235_switch() && s_d2sf && chicago_active() && s_assets_city == 0; }
static int32_t s_c235_rot[16];                 /* per leaf (event): the rotation this game frame (4096 = full turn) */
static int c235_bridge_rotation(int timer) {   /* event.c GetBridgeRotation */
    if (timer > 2600) return 0;
    if (timer > 1600) timer = 2600 - timer;
    else if (timer > 1000) timer = 1000;
    return (4096 - d2sf_rcos((timer * 2048) / 1000)) * 800 / 8192;
}
int u2_bridge_timer(int l, int32_t fc, int32_t* t);        /* C268 #79 (chicago/u2/u2_plugin.c) */
uint32_t u2_thrs_adjust(uint32_t want);                    /* C268 #79 (chicago/u2/u2_plugin.c) */
static uint32_t s_u2_thrs_base;
static void c235_restore(void);
static void c235_gates(void);
static int c235_leaf(uint32_t model, int32_t x, int32_t y, int32_t z, double T[3][3], int32_t np[3]);   /* C359 */
static void c311_restore(void);                /* C311 (#100, below) */
static int32_t c309_bridge_shift(void);         /* C328 (#103, chicago/c309/c309_demo.c) */
static void c235_frame(void) {                 /* GlobalTimeStep entry: this game frame's leaf rotations */
    c311_restore();                            /* C311 guard (a DrawCar without its DrawCarWheels call) */
    c235_restore();                            /* a moved leaf object never reaches the physics / collision */
    if (!c235_active()) { memset(s_c235_rot, 0, sizeof s_c235_rot); return; }
    c235_gates();
    static int lg = -1; static int32_t last[8];
    if (lg < 0) { const char* e = getenv("CHI_C235_LOG"); lg = e && *e == '1'; }
    uint32_t fc = psx_mod_read_word(0x800970D8u);
    const char* fx = getenv("CHI_C235_T0");               /* test aid: shift every timer (frames) */
    int32_t t0 = fx && *fx ? atoi(fx) : 0;
    t0 += c309_bridge_shift();                            /* C328 (#103): a Driver 2 attract demo keeps Driver 2's frame (CameraCnt) */
    const char* fh = getenv("CHI_C235_HOLD");             /* test aid: every timer held at this value */
    int32_t hold = fh && *fh ? atoi(fh) : -1;
    for (int n = 0; n < 8; n++) {
        int32_t off = ((0x6EF3 >> (n & 31)) & 255) * 32 % 8000;
        int32_t timer = hold >= 0 ? hold % 8000 : (int32_t)((((off + (int64_t)fc + t0) % 8000) + 8000) % 8000);
        int32_t r = c235_bridge_rotation(timer);
        s_c235_rot[2 * n] = r; s_c235_rot[2 * n + 1] = -r;
        for (int l = 0; l < 2; l++) {                      /* C268 #79: a Driver 2 mission's TriggerEvent holds a leaf */
            int32_t tl;
            if (u2_bridge_timer(2 * n + l, (int32_t)fc, &tl)) { int32_t rl = c235_bridge_rotation(tl); s_c235_rot[2 * n + l] = l ? -rl : rl; }
        }
        r = s_c235_rot[2 * n];
        if (lg && (r != 0) != (last[n] != 0))
            fprintf(stdout, "driver.chicago: C235 f%u bridge %d %s (timer %d)\n", (unsigned)fc, n + 1, r ? "rising" : "down", (int)timer);
        last[n] = r;
    }
}
/* Drawing the leaves (Driver 2: DrawEvents -> SetCamera rotates the CAMERA about the pivot line and DrawMapPSX draws the
 * event level's cell objects). Ours: the leaves' cell objects (D2 models 48 / 53 / 149 / 1113 / 1114 inside a leaf's span
 * at one of its crossings) are drawn by Driver 1's world_renderer 0x800307FC (entry hook) with the same rigid rotation:
 * the object's position goes to pivot + T (p - pivot) and its per-yang matrix (0x800A5E3C + yang x 32 = camera
 * 0x800BBE84 x yaw 0x800A6E8C[yang], built per frame by FUN_8002D7C4) to camera x T x yaw[yang]; both are put back at the
 * next renderer call / the next game frame. Driver 1's object cull (cull_objects 0x8002C5F0, entry-hooked too) tests the
 * raised position (#60 C235 leftover: a raised tip whose lowered spot was off screen used to drop). */
static const int32_t c235_cross[8][8] = {      /* count, crossing positions along the other axis (D2) */
    { 7, -227328, -162304, -141824, -121344, -100864, -80384, -59904 }, { 1, 324096 }, { 1, 247296 }, { 1, 247296 },
    { 1, 324096 }, { 1, -271360 }, { 5, -162304, -102912, -82432, -61952, -39936 }, { 3, 4137, 27648, 128000 } };
#define C235_SX 157724                          /* Chicago worldscale: D1 = D2 x 1.32 + (157724, -87099) */
#define C235_SZ (-87099)
#define C235_GATE 1204u                         /* D2 Chicago model GATE (only in sub-list level 100) */
static void c235_gates(void) {                  /* GATE: shape flag 0x10 (no collision, CheckScenaryCollisions) */
    uint32_t mdl = psx_mod_read_word(MODEL_TABLE_ADDR + 4u * C235_GATE);
    if (!mdl || (mdl & 0x1FFFFFFFu) < 0x10000u || !c999_real(C235_GATE, mdl)) return;
    uint32_t f = psx_mod_read_half(mdl);
    if (!(f & 0x10u)) psx_mod_write_half(mdl, f | 0x10u);
}
static uint32_t s_c235_obj, s_c235_mat_addr; static uint32_t s_c235_pos[3], s_c235_mat[5]; static int s_c235_pending;
static uint32_t s_c235_l_addr, s_c235_l[5];     /* C253: the object's model-space camera matrix (L table), when swapped */
static void c235_restore(void) {
    if (!s_c235_pending) return;
    for (uint32_t k = 0; k < 3u; k++) psx_mod_write_word(s_c235_obj + 4u * k, s_c235_pos[k]);
    for (uint32_t k = 0; k < 5u; k++) psx_mod_write_word(s_c235_mat_addr + 4u * k, s_c235_mat[k]);
    if (s_c235_l_addr) for (uint32_t k = 0; k < 5u; k++) psx_mod_write_word(s_c235_l_addr + 4u * k, s_c235_l[k]);
    s_c235_l_addr = 0;
    s_c235_pending = 0;
}
/* Ground tiles (the deck tiles 48 / 53 / 149 are tile models) go through FUN_80026794 (tile a0, its yang's matrix a1: loads
 * GTE R + TR) or, when the tile has the previous tile's yang, FUN_8002680C (TR only, R kept): both entry-hooked; on the
 * second path the leaf matrix goes straight into the GTE (cpu->gte_ctrl R11..R33) and the next plain tile on that path
 * gets its own yang's matrix back (s_c235_gte_dirty) */
static int s_c235_gte_dirty;
static void c235_gte_load(struct CPUState* cpu, uint32_t mat) {
    for (uint32_t k = 0; k < 5u; k++) cpu->gte_ctrl[k] = psx_mod_read_word(mat + 4u * k);
}
/* C234 (Infrastructure #59 07.11., user probe 43 'holes in the roads'): Driver 1 keeps one camera x yaw matrix per object
 * yang (64 x 32 B at 0x800A5E3C: R 3x3 shorts, +0x12 = the frame stamp, +0x14 T) but builds only yang 0 / 16 / 32 / 48
 * every frame (FUN_8002D7C4 loop at 0x8002D9A8); any other yang is built lazily by the object loop (0x8002D128..0x8002D198:
 * stamp != frame 0x8009707C -> MulMatrix0 0x80079E60(camera 0x800BBE84, yaw 0x800A6E8C[yang], entry)) - for buildings
 * only: the ground-tile path (0x8002D05C -> tile list) never builds it. Driver 1's own tiles all have yang % 16 == 0;
 * Driver 2's tiles use any yang, so a tile whose yang no building had this frame was drawn with a stale matrix (an older
 * camera: cracks / wedges at kerbs and screen edges that move with the camera) or one never built (all zero: every vertex
 * at the tile's origin = the whole near / mid ground missing, e.g. a level start in a car park). Driver 2 builds the
 * matrix for EVERY object, tiles included (REDRIVER2 draw.c DrawMapPSX: cmat->computed != current_object_computed_value
 * -> MulMatrix0, before the tile / building split). Here: at the tile helper FUN_80026794 (a1 = the yang's entry), a stale
 * entry (yang % 16 != 0) is built like the game's own lazy path (GTE MulMatrix0: (sum) >> 12, saturated to 16 bits) and
 * stamped. FUN_8002680C (same yang as the previous tile) keeps the GTE matrix this loaded. CHI_C234_TILEMAT (runtime;
 * =0 off). M8: a guest cave in the tile loop doing the object loop's lazy block (~12 words). */
static void c234_tile_matrix(struct CPUState* cpu, uint32_t address) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C234_TILEMAT"); on = !(e && *e == '0'); }   /* default ON (tested 07.11.) */
    if (!on || address != 0x80026794u) return;
    uint32_t mat = (cpu->gpr[5] & 0x1FFFFFFFu) | 0x80000000u;   /* the loop builds a1 with lui 0xA (KUSEG 0x000A5E3C) */
    if (mat < 0x800A5E3Cu || mat >= 0x800A5E3Cu + 64u * 32u || ((mat - 0x800A5E3Cu) & 31u)) return;
    uint32_t yang = (mat - 0x800A5E3Cu) >> 5;
    if (!(yang & 15u)) return;                                   /* built every frame by FUN_8002D7C4 */
    int32_t fr = (int32_t)psx_mod_read_word(0x8009707Cu);
    if ((int32_t)(int16_t)psx_mod_read_half(mat + 0x12u) == fr) return;   /* the game's own test (lh vs lw) */
    int32_t C[9], Y[9];
    for (uint32_t u = 0; u < 9u; u++) {
        C[u] = (int16_t)psx_mod_read_half(0x800BBE84u + 2u * u);
        Y[u] = (int16_t)psx_mod_read_half(0x800A6E8Cu + 32u * yang + 2u * u);
    }
    for (int p = 0; p < 3; p++)
        for (int q = 0; q < 3; q++) {
            int64_t s = 0;
            for (int k = 0; k < 3; k++) s += (int64_t)C[p * 3 + k] * Y[k * 3 + q];
            s >>= 12;
            if (s > 32767) s = 32767;
            if (s < -32768) s = -32768;
            psx_mod_write_half(mat + 2u * (uint32_t)(p * 3 + q), (uint16_t)(int16_t)s);
        }
    psx_mod_write_half(mat + 0x12u, (uint16_t)fr);
}
#include "chicago/c240/c240_events.c"   /* C240: Driver 2's free-roam events (El trains, Ferris wheel, boats) */
/* the rigid transform of one drawn object: position -> np, matrix -> camera x T x yaw[yang] (C235 leaves, C240 stand-ins) */
static void c235_apply(struct CPUState* cpu, uint32_t obj, uint32_t w3, uint32_t model, double T[3][3], const int32_t np[3],
                       int tile_r, int tile_m, int cull, int i, int32_t x, int32_t y, int32_t z) {
    /* camera x T x yaw[yang] (MATRIX shorts row-major, 4096 = 1) */
    uint32_t yang = (w3 >> 8) & 63u;
    double C[3][3], Y[3][3], M[3][3], R[3][3];
    for (int u = 0; u < 9; u++) {
        C[u / 3][u % 3] = (int16_t)psx_mod_read_half(0x800BBE84u + 2u * (uint32_t)u) / 4096.0;
        Y[u / 3][u % 3] = (int16_t)psx_mod_read_half(0x800A6E8Cu + 32u * yang + 2u * (uint32_t)u) / 4096.0;
    }
    for (int p = 0; p < 3; p++) for (int q = 0; q < 3; q++) { M[p][q] = 0; for (int k = 0; k < 3; k++) M[p][q] += T[p][k] * Y[k][q]; }
    for (int p = 0; p < 3; p++) for (int q = 0; q < 3; q++) { R[p][q] = 0; for (int k = 0; k < 3; k++) R[p][q] += C[p][k] * M[k][q]; }
    int16_t m[10];
    for (int u = 0; u < 9; u++) { long v = lround(R[u / 3][u % 3] * 4096.0); m[u] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v); }
    m[9] = 0;
    s_c235_obj = obj; s_c235_mat_addr = tile_m ? cpu->gpr[5] : 0x800A5E3Cu + 32u * yang;
    for (uint32_t k = 0; k < 3u; k++) s_c235_pos[k] = psx_mod_read_word(obj + 4u * k);
    for (uint32_t k = 0; k < 5u; k++) s_c235_mat[k] = psx_mod_read_word(s_c235_mat_addr + 4u * k);
    s_c235_pending = 1;
    {   static int lg = -1; static uint32_t n, lastfc;
        if (lg < 0) { const char* ev = getenv("CHI_C235_LOG"); lg = ev && *ev == '1'; }
        uint32_t fc = psx_mod_read_word(0x800970D8u);
        n++;
        if (lg && fc / 60u != lastfc / 60u) {
            lastfc = fc;
            fprintf(stdout, "driver.chicago: C235D f%u leaf %d obj model %u (%d %d %d) -> (%d %d %d) yang %u, %u moved\n", (unsigned)fc, i,
                    (unsigned)model, (int)x, (int)y, (int)z, (int)np[0], (int)np[1], (int)np[2], (unsigned)yang, (unsigned)n);
        }
    }
    for (uint32_t k = 0; k < 3u; k++) psx_mod_write_word(obj + 4u * k, (uint32_t)np[k]);
    if (cull) return;                                /* position only; the matrix table stays */
    for (uint32_t k = 0; k < 5u; k++) {
        uint32_t w = (uint32_t)(uint16_t)m[2 * k] | (uint32_t)(uint16_t)m[2 * k + 1] << 16;
        if (tile_r) cpu->gte_ctrl[k] = w;
        else psx_mod_write_word(s_c235_mat_addr + 4u * k, w);
    }
    if (tile_r || tile_m) s_c235_gte_dirty = 1;
    /* C253: world_renderer 0x800307FC also turns (object - camera) into model space with the L table 0x800A668C[yang]
     * (= yaw[yang] transposed, FUN_8002DC24) for its whole-group back-face test: a raised girder kept its lowered
     * orientation there (faces culled / shown as if lowered). Here L = (T x yaw)^T, put back with the rest. */
    if (!tile_r && !tile_m && c253_on()) {
        static int lt = -1;
        if (lt < 0) { const char* e = getenv("CHI_C253_LTAB"); lt = !(e && *e == '0'); }
        if (lt) {
            s_c235_l_addr = 0x800A668Cu + 32u * yang;
            for (uint32_t k = 0; k < 5u; k++) s_c235_l[k] = psx_mod_read_word(s_c235_l_addr + 4u * k);
            int16_t l[10];
            for (int u = 0; u < 9; u++) { long v = lround(M[u % 3][u / 3] * 4096.0); l[u] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v); }
            l[9] = (int16_t)(s_c235_l[4] >> 16);
            for (uint32_t k = 0; k < 5u; k++)
                psx_mod_write_word(s_c235_l_addr + 4u * k, (uint32_t)(uint16_t)l[2 * k] | (uint32_t)(uint16_t)l[2 * k + 1] << 16);
        }
    }
    return;
}
/* C481 (Infrastructure #180, 19.11., user probe 54 snap 5: Rio viaduct deck 'see-through gap'): Driver 2 pushes a model back in the
 * ordering table by its header zBias (byte +7): REDRIVER2 draw.c DrawAllBuildings 'plotContext.ot = ot + 8 + max(zBias - 64, 0) * 4'
 * (RenderModel the same). The viaduct pillar (Rio model 213, zBias 79 = 60 slots) stands 256 under the deck: Driver 2 draws the deck's
 * tile pieces (+133) over it; ours sorted its polygons at their own depth with no zBias (Driver 1 has none: byte 0 in its cities), so
 * the pillar's cross-beam painted over the deck's near pieces (C344 +176) = the 'gap'. Fix CHI_C481=1 (runtime, default OFF): in a
 * Driver 2 city, at every world_renderer 0x800307FC entry (one per object) the sorted-polygon OT base 0x1F8001AC (FUN_8002D0F4 writes
 * it once per frame; read by the polygon handlers, e.g. 0x80030E60) = base + max(zBias - 64, 0) x 4 x 1.32 slots (the converter keeps
 * Driver 2's zBias in byte +7), and a2 (the object's own OT base: plain / 2 x 2 polygons at the origin slot, unsorted list) by the
 * same; capped so the farthest slot stays inside the 0x4200-byte OT. 0x1AC is read only by world_renderer's handlers (0x80030E60 /
 * 0x800315D4) and rewritten every frame, so it is left as the last object set it. Driver 1 cities: nothing written. CHI_C481_K = scale x100 (default 132).
 * M8 (PS1 path): 6-8 words in world_renderer's entry (lbu zBias, subtract, sll, add to the 0x1AC base) - host-only until then. */
#include "chicago/c916/c916_ground.c"   /* C916 / C916B (#423): kerb cracks, nothing under the ground shows through it */
static uint32_t s_c481_base, s_c481_set;                /* 0x1AC as FUN_8002D0F4 left it / the value we wrote (0 = none) */
static int c481_on(void) {
    static int on = -1, k = 132;
    if (on < 0) { const char* e = getenv("CHI_C481"); on = e && *e == '1'; e = getenv("CHI_C481_K"); if (e && *e) k = atoi(e); }
    return on ? k : 0;
}
static void c481_restore(void) {
    if (s_c481_set && psx_mod_read_word(0x1F8001ACu) == s_c481_set) psx_mod_write_word(0x1F8001ACu, s_c481_base);
    s_c481_set = 0;
}
static void c481_draw_entry(struct CPUState* cpu) {
    int k = c481_on();
    if (!k) return;
    uint32_t cur = psx_mod_read_word(0x1F8001ACu);
    if (!s_c481_set || cur != s_c481_set) s_c481_base = cur;            /* a new frame's base (or a foreign write) */
    if (!chicago_active()) { c481_restore(); return; }
    uint32_t obj = cpu->gpr[4], model = psx_mod_read_word(obj + 12u) >> 16;
    /* the model table world_renderer reads (lui / addiu a0 at 0x800308EC: 0x80115600 since S4a, 0x800A0E20 in the disc exe) */
    uint32_t i0 = psx_mod_read_word(0x800308ECu), i1 = psx_mod_read_word(0x800308F0u);
    if ((i0 >> 16) != 0x3C04u || (i1 >> 16) != 0x2484u) { c481_restore(); return; }
    uint32_t mp = psx_mod_read_word(((i0 & 0xFFFFu) << 16) + (uint32_t)(int32_t)(int16_t)(i1 & 0xFFFFu) + 4u * model);
    {   static int lg = -1; static uint32_t n;
        if (lg < 0) { const char* e = getenv("CHI_C481_LOG"); lg = e && *e == '1'; }
        if (lg && n++ < 20u) fprintf(stdout, "driver.chicago: C481e obj %08x model %u mp %08x w1 %08x cur %08x\n", (unsigned)obj, (unsigned)model,
                                     (unsigned)mp, (unsigned)psx_mod_read_word(mp + 4u), (unsigned)cur);
    }
    if ((mp & 0x1FFFFFu) == 0u) { c481_restore(); return; }
    int zb = (int)(psx_mod_read_word(mp + 4u) >> 24) - 64;
    int push = 0;                                                        /* C916B (#423): the object lies under a ground tile */
    if (c916b_on()) { uint64_t t0 = c916_now(); push = c916_push(obj); c916_lap(t0); }
    if (zb <= 0 && push <= 0) { if (cur != s_c481_base) psx_mod_write_word(0x1F8001ACu, s_c481_base); s_c481_set = s_c481_base; return; }
    int bias = zb > 0 ? (zb * 4 * k + 50) / 100 : 0;                     /* slots */
    if (push > bias) bias = push;                                        /* C916B: Driver 2's own zBias counts towards it */
    /* cap: base + (farthest polygon offset) + bias must stay inside the OT (0x4200 bytes from draw_buffer[1]) */
    uint32_t db = psx_mod_read_word(0x80097530u), ot0 = psx_mod_read_word(db + 4u);
    int32_t dx = (int32_t)psx_mod_read_word(obj) - (int32_t)psx_mod_read_word(0x8008A8F0u);
    int32_t dy = (int32_t)psx_mod_read_word(obj + 4u) - (c876_on() ? c876_cam_y((int32_t)psx_mod_read_word(obj + 4u)) : (int32_t)psx_mod_read_word(0x8008A8F4u));   /* C876 (#371) */
    int32_t dz = (int32_t)psx_mod_read_word(obj + 8u) - (int32_t)psx_mod_read_word(0x8008A8F8u);
    double dist = sqrt((double)dx * dx + (double)dy * dy + (double)dz * dz);   /* >= any polygon's SZ minus the radius */
    int32_t rad = (int16_t)(psx_mod_read_word(mp + 8u) & 0xFFFFu);
    int64_t far = (int64_t)((dist + 2.0 * (rad > 0 ? rad : 0) + 512.0) / 2.0);   /* bytes: (sum of 4 SZ >> 3) = avg SZ / 2 */
    if (far < 0) far = 0;
    if (far > 0x3FFC) far = 0x3FFC;
    int64_t room = (int64_t)ot0 + 0x41FC - (int64_t)s_c481_base - far;  /* bytes left after the farthest slot */
    int64_t add = (int64_t)bias * 4;
    /* plain / 2 x 2 polygons and the unsorted list use the object's own slot a2 + (origin z / 2, + 0x1000, clamped 0x3FFC) */
    int64_t uns = (int64_t)(dist / 2.0) + 0x1000 + 0x100;             /* its unsorted-list offset (origin z / 2 + 0x1000) */
    if (uns > 0x3FFC) uns = 0x3FFC;
    if (uns < far) uns = far;
    int64_t room2 = (int64_t)ot0 + 0x41FC - (int64_t)cpu->gpr[6] - uns;
    if (room2 < room) room = room2;
    if (add > room) add = room > 0 ? (room & ~3LL) : 0;
    uint32_t v = s_c481_base + (uint32_t)add;
    if (cur != v) psx_mod_write_word(0x1F8001ACu, v);
    s_c481_set = v;
    cpu->gpr[6] += (uint32_t)add;                                       /* a2 = this object's OT base (the caller reloads it) */
    {   static int lg = -1; static uint32_t n;                          /* test aid CHI_C481_LOG=1: first 60 biased objects */
        if (lg < 0) { const char* e = getenv("CHI_C481_LOG"); lg = e && *e == '1'; }
        if (lg && n++ < 60u)
            fprintf(stdout, "driver.chicago: C481 model %u zb %d bias %d add %d dist %d base %08x ot0 %08x v %08x\n", (unsigned)model, zb, bias,
                    (int)add, (int)dist, (unsigned)s_c481_base, (unsigned)ot0, (unsigned)v);
    }
}
static int c658_cull(struct CPUState* cpu);   /* C658 (#222, chicago/u2/u2_trucks.c) */
static void c235_draw_entry(struct CPUState* cpu, uint32_t address) {
    if (address == 0x800307FCu) c481_draw_entry(cpu);   /* C481 (#180): Driver 2's per-model zBias (CHI_C481, default OFF) */
    else if (address != 0x8002C5F0u && c916b_on()) {     /* C916B (#423): a ground tile (called inside FUN_8002726C) */
        uint32_t ra = cpu->gpr[31] | 0x80000000u;
        if (ra >= 0x8002726Cu && ra < 0x80027620u && chicago_active()) { uint64_t t0 = c916_now(); c916_tile(cpu->gpr[4]); c916_lap(t0); }
    }
    c234_tile_matrix(cpu, address);                      /* C234: before C235 saves / replaces a leaf tile's matrix */
    c235_restore();
    u2e2_colour_restore();                               /* C268 #89 r4: the burnt boat's facing colours (no-op otherwise) */
    int on235 = c235_active(), on240 = c240_city() >= 0;
    if (!on235 && !on240) { s_c235_gte_dirty = 0; return; }
    if (address == 0x8002C5F0u && c240_cull_record(cpu)) return;   /* C240: an El-train record (a0 = its position) */
    if (address == 0x8002C5F0u && c658_cull(cpu)) return;          /* C658 (#222, CHI_C658): the LORRY level-100 placement is never drawn */
    uint32_t obj = cpu->gpr[4], w3 = psx_mod_read_word(obj + 12u), model = w3 >> 16;
    int tile_r = address == 0x8002680Cu, tile_m = address == 0x80026794u;
    int cull = address == 0x8002C5F0u;                   /* cull_objects (a0 = the object): test the RAISED position */
    if (tile_m) s_c235_gte_dirty = 0;                    /* reloads R itself */
    if (tile_r && s_c235_gte_dirty) {                    /* a plain tile after a leaf tile of the same yang */
        c235_gte_load(cpu, 0x800A5E3Cu + 32u * ((w3 >> 8) & 63u));
        s_c235_gte_dirty = 0;
    }
    if (on235 && model == C235_GATE) {
        /* Driver 2 sub-list level 100 (68 bridge GATEs, never drawn or collided in Driver 2: GetFirstPackedCop level -1
         * stops at the first 0x4000 header) sits in our default lists (d2cells.extract flattens the sub-lists): drawn
         * far below the street here (put back at the next call), no collision via c235_gates */
        s_c235_obj = obj; s_c235_mat_addr = 0x800A5E3Cu + 32u * ((w3 >> 8) & 63u);
        for (uint32_t k = 0; k < 3u; k++) s_c235_pos[k] = psx_mod_read_word(obj + 4u * k);
        for (uint32_t k = 0; k < 5u; k++) s_c235_mat[k] = psx_mod_read_word(s_c235_mat_addr + 4u * k);
        s_c235_pending = 1;
        psx_mod_write_word(obj + 4u, s_c235_pos[1] + 30000u);
        return;
    }
    int32_t x = (int32_t)psx_mod_read_word(obj), y = (int32_t)psx_mod_read_word(obj + 4u), z = (int32_t)psx_mod_read_word(obj + 8u);
    {   static int dbg = -1; static uint32_t n;
        if (dbg < 0) { const char* e = getenv("CHI_C240_DBG"); dbg = e && *e == '1'; }
        if (dbg && (model == 907u || model == 1144u || model == 1162u || model == 1476u || model == 1229u) && n++ < 40u)
            fprintf(stdout, "driver.chicago: C240D addr %08x model %u pos %d %d %d\n", (unsigned)address, (unsigned)model, (int)x, (int)y, (int)z);
    }
    if (on240) {                                         /* C240: Driver 2's event stand-ins (Ferris wheel, boats) */
        double T[3][3]; int32_t np[3];
        if (c240_xform(model, x, y, z, T, np)) { c235_apply(cpu, obj, w3, model, T, np, tile_r, tile_m, cull, -1, x, y, z); return; }
    }
    if (!on235) return;
    double T[3][3]; int32_t np[3];
    int i = c235_leaf(model, x, y, z, T, np);
    if (i >= 0) c235_apply(cpu, obj, w3, model, T, np, tile_r, tile_m, cull, i, x, y, z);
}
/* the C235 leaf a drawn object at (x, y, z) belongs to (models 48 / 53 / 149 / 1113 / 1114 inside a raised leaf's span at one of
 * its crossings): its rotation T and its new position np; -1 = none (C359: also asked by the C656 / C738 tile pass) */
static int c235_leaf(uint32_t model, int32_t x, int32_t y, int32_t z, double T[3][3], int32_t np[3]) {
    if (model != 48u && model != 53u && model != 149u && model != 1113u && model != 1114u) return -1;
    for (int i = 0; i < 16; i++) {
        int32_t rot = s_c235_rot[i];
        if (!rot) continue;
        const int32_t* e = c235_tab[i >> 1];
        int ax = e[3];                                         /* 1: leaf along x (pivot x), 0: along z */
        int32_t piv = (int32_t)lround(((i & 1) ? e[2] : e[0]) * 1.32) + (ax ? C235_SX : C235_SZ);
        int32_t cen = (int32_t)lround(e[1] * 1.32) + (ax ? C235_SX : C235_SZ);
        int32_t a = ax ? x : z, b = ax ? z : x;
        /* the girders (1113 / 1114) stand ON the pivot line, the deck tiles 512 .. 6656 (D2) from it */
        if (!(cen > piv ? (a >= piv - 8 && a < cen) : (a <= piv + 8 && a > cen))) continue;
        const int32_t* cr = c235_cross[i >> 1];
        int hit = 0;
        /* C253: bridge 8's third crossing (128000) has no event objects in Driver 2 (its deck is in the default list,
         * plain surface 409): never lifted there */
        int ncr = (c253_on() && (i >> 1) == 7) ? 2 : cr[0];
        for (int k = 1; k <= ncr && !hit; k++) {
            int32_t c = (int32_t)lround(cr[k] * 1.32) + (ax ? C235_SZ : C235_SX);
            hit = labs(b - c) < 5000;                          /* widest deck +-3584 D2 = 4731 */
        }
        if (!hit) continue;
        static int ys = 0;
        if (!ys) { const char* ev = getenv("CHI_C235_YSIGN"); ys = ev && *ev == '-' ? -1 : 1; }
        double r = rot * 6.283185307179586 / 4096.0, c = cos(r), s = sin(r) * ys;
        if (ax) { double t[3][3] = { { c, s, 0 }, { -s, c, 0 }, { 0, 0, 1 } }; memcpy(T, t, sizeof t); }
        else    { double t[3][3] = { { 1, 0, 0 }, { 0, c, -s }, { 0, s, c } }; memcpy(T, t, sizeof t); }
        double d[3] = { ax ? (double)(x - piv) : 0.0, (double)y, ax ? 0.0 : (double)(z - piv) };
        np[0] = (int32_t)lround((ax ? piv : x) + T[0][0] * d[0] + T[0][1] * d[1] + T[0][2] * d[2]);
        np[1] = (int32_t)lround(T[1][0] * d[0] + T[1][1] * d[1] + T[1][2] * d[2]);
        np[2] = (int32_t)lround((ax ? z : piv) + T[2][0] * d[0] + T[2][1] * d[1] + T[2][2] * d[2]);
        return i;
    }
    return -1;
}
/* C359 (Infrastructure #359, 10.12., user probe 77 'the bridge in chicago doesnt render properly at certain angles when going up'):
 * a rising Chicago leaf (LiftingBridges entry 8, the river bridge at x 163185) lost its road deck: the deck tiles (48 / 53, C235
 * rotated through the tile helpers' GTE matrix) are cut by the C656 / C738 tile pass (#278), which rebuilt each tile's polygons
 * from the UNROTATED model at street level: C738 dropped every primitive with a vertex > 96 px outside that flat outline (the
 * raised deck is above it) and C656 judged facing on the flat polygons. What stayed was the deck's flat-looking near rows and the
 * PATH1 sides (149, small, inside the margin), the 'bare pillars' at steep angles. Driver 2 draws a leaf's cells through a camera
 * rotated about the pivot (REDRIVER2 event.c DrawEvents -> SetCamera + DrawMapPSX) and culls each tile polygon by NCLIP of its real
 * screen vertices (tile.c Tile1x1 / drawMesh), so a raised leaf is judged in its raised place. CHI_C359=1 (runtime, default OFF):
 * the tile pass builds a leaf tile's polygons with the leaf's rotation and raised position (c235_leaf, the transform C235 draws it
 * with). M8: C656 / C738 are host-only (their own M8 note: NCLIP in the tile emitters); with that PS1 path the GTE already holds
 * the rotated matrix, nothing extra. */
static int c359_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C359"); v = e && *e == '1'; } return v; }
static void c359_tile_geom(uint32_t obj, uint32_t model, double Y[9], double pos[3]) {
    if (!c359_on() || !c235_active()) return;
    int32_t p[3];
    int moved = s_c235_pending && s_c235_obj == obj;           /* C235's hook ran first: the object holds the raised spot */
    for (uint32_t k = 0; k < 3u; k++) p[k] = moved ? (int32_t)s_c235_pos[k] : (int32_t)pos[k];
    double T[3][3]; int32_t np[3];
    if (c235_leaf(model, p[0], p[1], p[2], T, np) < 0) return;
    double M[9];
    for (int a = 0; a < 3; a++) for (int b = 0; b < 3; b++) M[3 * a + b] = T[a][0] * Y[b] + T[a][1] * Y[3 + b] + T[a][2] * Y[6 + b];
    for (int k = 0; k < 9; k++) Y[k] = M[k];
    for (int k = 0; k < 3; k++) pos[k] = np[k];
}
