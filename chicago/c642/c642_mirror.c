/* C642 MIRROR cheat (Infrastructure #215, 24.11., user go 24.11.: approach B of #213's study devtest/infra213/mirror_study.md).
 * Included by driver_chicago.c right after chicago/c627/c627_cheats.c (before the Cheats screen code). Runtime switch CHI_C642
 * (default OFF): it only enables the menu row and the code below; the cheat itself is turned on in the cheat menu (world page,
 * next to ANTIPODEAN; no either-or partner: MIRROR + ANTIPODEAN = a plain vertical flip with left = left).
 * Word = Driver 1's own dormant left-right flag 0x8009D8F0 ("backwards mode"): both camera builders (FUN_8003D810 player camera,
 * FUN_8004EB7C every other camera) negate row 0 of the inverse camera matrix 0x800BBE84 when ANTI 0x8009D8EC != MIRR, so every
 * 3D draw, the sky, sun and lights are mirrored by Driver 1 itself. What Driver 1 never finished is added here as code words
 * (C572 method: written only while the cheat is on, Driver 1's words back when it is off = classic bit for bit):
 *   cull  (follows MIRR): the screen winding flips -> every GTE NCLIP back-face test takes the other sign: NormalClip
 *         FUN_8007B1E8 returns -MAC0 (its 20 callers = the model polygon handlers, cars / LODs), near tiles FUN_800287A4,
 *         DrawWheelObject, both car body drawers (C66 forms); host drawers: c364 (C364 / C496), c204 Tanner (CPU cross product).
 *   input (MIRR && !ANTI): LEFT / RIGHT swapped in the main loop's control word 0x80097124 (the L+R cancel kept), analog X
 *         mirrored in StepGame, look L2 / R2 swapped (both player cameras). Both BEFORE the replay recorder FUN_8005BFF0, so a
 *         replay holds the swapped pad and plays back identically with the cheat on or off; Tanner on foot (c204) reads the
 *         recorded pad and follows. Only in play: the frontend / pause menus never read 0x80097124.
 *   map   (MIRR && !ANTI): minimap tiles FUN_8005474C (row 0 of its matrix x -3/2) and the marker transform FUN_800539C8
 *         (row 0 negated): map, blips, target pointer, circles mirrored around the minimap centre; the arrow stays up.
 *   full map (MIRR && !ANTI, only while the pause map is open): a DrawPrim wrapper mirrors every map prim (see s_c642_cave).
 *   director (MIRR && !ANTI): Driver 1's replay director orbit / free-camera sideways follow the screen (s_c642_dir).
 *   sound: nothing to do - Driver 1's 3D channels are mono (FUN_8004E5E4 writes L = R) and every Driver 2 port of ours pans
 *         from row 0 of 0x800BBE84 (c590amb_mix / c383_mix), which the flag already negates; host: C565 scroll plans off and
 *         the C483 map pan d-pad swapped while mirrored.
 * Replay header 0x80097644 bit 31 = MIRR (host side, like #207's bit 30): a saved replay is shown mirrored. Attract demo: MIRR
 * cleared while it runs and put back after it.
 * PS1 path (M8): the words are plain guest code; a guest patcher in the cheat menu / level start / pause map (as C572 / C574)
 * or a native exe group gated on the flag in an exe window. Host-only: the menu row / header bit (as C88 / #191 / #204), the
 * c364 / c204 drawers (host-only already), the full-map wrapper's home (ProcessCarPad's body while paused: no free exe cave). */
#define C642_MIRR 0x8009D8F0u
#define C642_ANTI 0x8009D8ECu
#define C642_HBIT 0x80000000u
typedef struct { uint32_t a, old, nw; } C642W;
static const C642W s_c642_cull[8] = {
    { 0x8007B208u, 0x00000000u, 0x00021023u },   /* NormalClip FUN_8007B1E8: delay slot 'subu v0, zero, v0' = return -MAC0 */
    { 0x80028A5Cu, 0x0440000Cu, 0x1C40000Cu },   /* near tiles FUN_800287A4: bltz -> bgtz (skip if MAC0 > 0) */
    { 0x8003B8C8u, 0x04410003u, 0x18400003u },   /* DrawWheelObject: facing test bgez -> blez */
    { 0x8003E0E0u, 0x04400048u, 0x1C400048u },   /* car body FUN_8003DF94 (C66 form): bltz -> bgtz */
    { 0x8003E378u, 0x25220028u, 0x01E07827u },   /* car body FUN_8003E244 (C66 form): 'nor t7, t7, zero' (t7 = ~MAC0, then | near flag) */
    { 0x8003E37Cu, 0xE84C0008u, 0xE92C0030u },   /*   the second prim's SXY stores t1-relative (the freed 'addiu v0, t1, 0x28') */
    { 0x8003E380u, 0xE84D0010u, 0xE92D0038u },
    { 0x8003E384u, 0xE84E0018u, 0xE92E0040u },
};
static const C642W s_c642_input[20] = {
    /* main loop 0x800237D8..0x80023810 (FUN_8002360C): w = pad (gp 0xDBC = 0x8009752C), f = w & 0xA000 (LEFT | RIGHT);
     * 0x8009752C = f == 0xA000 ? w ^ 0xA000 : w (Driver 1's L+R cancel), 0x80097124 = f ? w ^ 0xA000 : w (cancel + swap) */
    { 0x800237D8u, 0x3C030009u, 0x97830DBCu }, { 0x800237DCu, 0x9463752Cu, 0x00000000u }, { 0x800237E0u, 0x00000000u, 0x3062A000u },
    { 0x800237E4u, 0x30622000u, 0x3841A000u }, { 0x800237E8u, 0x10400005u, 0x0002102Bu }, { 0x800237ECu, 0x30628000u, 0x2C210001u },
    { 0x800237F0u, 0x10400003u, 0x00021023u }, { 0x800237F4u, 0x30625FFFu, 0x00010823u }, { 0x800237F8u, 0x3C010009u, 0x3042A000u },
    { 0x800237FCu, 0xA422752Cu, 0x3021A000u }, { 0x80023800u, 0x3C020009u, 0x00431026u }, { 0x80023804u, 0x9442752Cu, 0x00611826u },
    { 0x80023808u, 0x3C030009u, 0xA7830DBCu }, { 0x8002380Cu, 0x8C636FE4u, 0x8F830874u }, { 0x80023810u, 0xA78209B4u, 0xA78209B4u },
    { 0x80023168u, 0x2445FF80u, 0x3845007Fu },   /* StepGame: analog X 'addiu a1, v0, -0x80' -> 'xori a1, v0, 0x7F' (0x7F - x as a byte) */
    { 0x8003D948u, 0x3C020400u, 0x3C02FC00u },   /* FUN_8003D810: look L2 / R2 angles swapped */
    { 0x8003D980u, 0x3C02FC00u, 0x3C020400u },
    { 0x8003DC68u, 0x3C020400u, 0x3C02FC00u },   /* FUN_8003DC00: the same */
    { 0x8003DCA0u, 0x3C02FC00u, 0x3C020400u },
};
static const C642W s_c642_map[8] = {
    { 0x80053A98u, 0x00451023u, 0x00A21023u },   /* marker transform FUN_800539C8: m[0][0] = sign - q (negated) */
    { 0x80053AACu, 0x00441023u, 0x00821023u },   /*   m[0][2] */
    { 0x80054EC0u, 0x00022040u, 0x00022080u },   /* minimap tiles FUN_8005474C: m[0][k] = (k - 4k) >> 1 (x -3/2) instead of 3k >> 1 */
    { 0x80054EC4u, 0x00822021u, 0x00442023u },
    { 0x80054EC8u, 0x00061840u, 0x00061880u },
    { 0x80054ECCu, 0x00661821u, 0x00C31823u },
    { 0x80054ED0u, 0x00051040u, 0x00051080u },
    { 0x80054ED4u, 0x00451021u, 0x00A21023u },
};
/* full map (MIRR && !ANTI, only while the pause map is open, 0x800967E8): every prim the full map sends through DrawPrim
 * FUN_80074628 goes through a wrapper first that mirrors its x around the screen centre (polygons / lines x' = 512 - x per vertex,
 * rectangles x' = 512 - x - w), then jumps to DrawPrim: map tiles, paper, player arrow, target marker + line, all in one place
 * for the Driver 1 and the Driver 2 (C122 / C483 MAPC) layouts. The 'Press Any Button' text (FUN_8005CC68 0x8005CDC4) keeps
 * DrawPrim. The wrapper (57 words) lives in ProcessCarPad FUN_8001FF24's body (0x8001FF80..) ONLY while the map is open: physics
 * does not run in the pause menu (no free exe cave: refscan). Gen: devtest/infra215/gen642.py (exe_patches.asm). */
static const C642W s_c642_cave[57] = {
    { 0x8001FF80u, 0x001410C2u, 0x90880007u },
    { 0x8001FF84u, 0x08007FEEu, 0x240D0200u },
    { 0x8001FF88u, 0x30420001u, 0x00084942u },
    { 0x8001FF8Cu, 0x8E620188u, 0x240A0001u },
    { 0x8001FF90u, 0x00000000u, 0x152A0014u },
    { 0x8001FF94u, 0x30420008u, 0x310B0010u },
    { 0x8001FF98u, 0x14400009u, 0x310C0008u },
    { 0x8001FF9Cu, 0x32820008u, 0x11800002u },
    { 0x8001FFA0u, 0x10400007u, 0x240E0003u },
    { 0x8001FFA4u, 0x00000000u, 0x240E0004u },
    { 0x8001FFA8u, 0x3C020009u, 0x310C0004u },
    { 0x8001FFACu, 0x8C427080u, 0x000C602Bu },
    { 0x8001FFB0u, 0x00000000u, 0x000B582Bu },
    { 0x8001FFB4u, 0x38420008u, 0x016C7821u },
    { 0x8001FFB8u, 0x3C010009u, 0x25EF0001u },
    { 0x8001FFBCu, 0xAC227080u, 0x000F7880u },
    { 0x8001FFC0u, 0x3C030009u, 0x24980008u },
    { 0x8001FFC4u, 0x8C6367F4u, 0x87190000u },
    { 0x8001FFC8u, 0x24020016u, 0x25CEFFFFu },
    { 0x8001FFCCu, 0x1062001Bu, 0x01B9C823u },
    { 0x8001FFD0u, 0x00000000u, 0xA7190000u },
    { 0x8001FFD4u, 0x16A00019u, 0x15C0FFFBu },
    { 0x8001FFD8u, 0x00000000u, 0x030FC021u },
    { 0x8001FFDCu, 0x8F830018u, 0x0801D18Au },
    { 0x8001FFE0u, 0x00000000u, 0x00000000u },
    { 0x8001FFE4u, 0x28622711u, 0x240A0002u },
    { 0x8001FFE8u, 0x14400014u, 0x152A0008u },
    { 0x8001FFECu, 0x2464D8F0u, 0x310C0008u },
    { 0x8001FFF0u, 0x28822711u, 0x1580001Au },
    { 0x8001FFF4u, 0x14400002u, 0x240E0002u },
    { 0x8001FFF8u, 0x00000000u, 0x000B582Bu },
    { 0x8001FFFCu, 0x24042710u, 0x256F0001u },
    { 0x80020000u, 0x8F8308A8u, 0x000F7880u },
    { 0x80020004u, 0x00000000u, 0x1000FFEFu },
    { 0x80020008u, 0x00640018u, 0x24980008u },
    { 0x8002000Cu, 0x00001812u, 0x240A0003u },
    { 0x80020010u, 0x3C0268DBu, 0x152A0012u },
    { 0x80020014u, 0x34428BADu, 0x310B0018u },
    { 0x80020018u, 0x00620018u, 0x240E0001u },
    { 0x8002001Cu, 0x00031FC3u, 0x240A0008u },
    { 0x80020020u, 0x00004010u, 0x116A0009u },
    { 0x80020024u, 0x00081303u, 0x240A0010u },
    { 0x80020028u, 0x00431023u, 0x116A0007u },
    { 0x8002002Cu, 0xAF82089Cu, 0x240E0008u },
    { 0x80020030u, 0xAF8208C4u, 0x240A0018u },
    { 0x80020034u, 0x08008011u, 0x116A0004u },
    { 0x80020038u, 0x00000000u, 0x240E0010u },
    { 0x8002003Cu, 0xAF80089Cu, 0x310C0004u },
    { 0x80020040u, 0xAF8008C4u, 0x008C6021u },
    { 0x80020044u, 0x8262017Eu, 0x958E000Cu },
    { 0x80020048u, 0x00000000u, 0x84990008u },
    { 0x8002004Cu, 0x2842005Bu, 0x00000000u },
    { 0x80020050u, 0x14400004u, 0x01B9C823u },
    { 0x80020054u, 0x32820010u, 0x032EC823u },
    { 0x80020058u, 0x2402005Au, 0xA4990008u },
    { 0x8002005Cu, 0xA262017Eu, 0x0801D18Au },
    { 0x80020060u, 0x32820010u, 0x00000000u },
};
static const C642W s_c642_fmap[9] = {
    { 0x80053DA4u, 0x0C01D18Au, 0x0C007FE0u },
    { 0x80057B58u, 0x0C01D18Au, 0x0C007FE0u },
    { 0x80057E24u, 0x0C01D18Au, 0x0C007FE0u },
    { 0x80057F58u, 0x0C01D18Au, 0x0C007FE0u },
    { 0x800580F0u, 0x0C01D18Au, 0x0C007FE0u },
    { 0x80058260u, 0x0C01D18Au, 0x0C007FE0u },
    { 0x80058500u, 0x0C01D18Au, 0x0C007FE0u },
    { 0x800585ACu, 0x0C01D18Au, 0x0C007FE0u },
    { 0x800587B4u, 0x0C01D18Au, 0x0C007FE0u },
};
/* replay director (Driver 1's ControlReplay 0x80059D94; MIRR && !ANTI): the orbit (mode 2) and the free camera's sideways move
 * (mode 3) take the other d-pad side, so the picture moves the way the d-pad points; the icon bar and the timeline (2D) stay */
static const C642W s_c642_dir[4] = {
    { 0x8005A148u, 0x30428000u, 0x30422000u },   /* orbit: the LEFT test reads RIGHT */
    { 0x8005A16Cu, 0x30822000u, 0x30828000u },   /*   and the RIGHT test LEFT */
    { 0x8005A368u, 0x30628000u, 0x30622000u },   /* free camera: the same */
    { 0x8005A3A4u, 0x30422000u, 0x30428000u },
};
/* C663 (#225, user probe-60 feedback 25.11.: 'look left / right goes the wrong way'), CHI_C663 runtime, default OFF, needs CHI_C642:
 * Driver 1 has THREE player cameras that read look L2 / R2 (raw pad 0x8009752C bits 1 / 2 -> look target gp+0x304 = +-0x04000000):
 * camera type 0 (0x80096897; the default chase camera the game starts in, FUN_8003CFE8 via the main loop's jump table 0x80010324),
 * types 2 / 3 / 4 (FUN_8003D810) and type 8 (FUN_8003DC00). #215's input group swapped the last two only; the default camera kept
 * Driver 1's direction, which the mirrored picture shows the wrong way round. Same swap here for FUN_8003CFE8 (its entry
 * 0x8003CFE8 sits in page 0x8003C000, the words in 0x8003D000: entry re-written, C572). Film Director: ControlReplay's rotate mode
 * (0x80096DA8 = 4: yaw 0x80096C4A, LEFT +4 / RIGHT -4 per frame) had no swap -> LEFT turned the mirrored view right; its LEFT /
 * RIGHT tests swapped like #215's orbit / free-camera words. Timeline, icon bar, up / down, height and zoom keys stay Driver 1's
 * (2D or vertical / distance = not mirrored). PS1 path: plain guest words (same as #215's groups). */
static const C642W s_c663_look[2] = {
    { 0x8003D064u, 0x3C020400u, 0x3C02FC00u },   /* FUN_8003CFE8 (camera type 0): look L2 / R2 angles swapped */
    { 0x8003D09Cu, 0x3C02FC00u, 0x3C020400u },
};
static const C642W s_c663_dir[2] = {
    { 0x8005A780u, 0x30428000u, 0x30422000u },   /* director rotate (mode 4): the LEFT test reads RIGHT */
    { 0x8005A7A4u, 0x30822000u, 0x30828000u },   /*   and the RIGHT test LEFT */
};
static int c663_on(void) { static int v = -1; return c5_sw("CHI_C663", &v); }
static int c642_on(void) { static int v = -1; return c5_sw("CHI_C642", &v); }
static int c642_log(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C642_LOG"); v = e && *e == '1'; } return v; }
/* ACCESSORS (c364 drawers here, c204_plugin.c Tanner): MIRROR in effect = the screen winding is flipped */
int chi_c642_mirr(void) { return c642_on() && psx_mod_read_word(C642_MIRR) != 0u && !c5_demo(); }
/* the screen X is flipped (MIRROR without ANTIPODEAN): input, maps and sound follow this */
int chi_c642_flipx(void) { return chi_c642_mirr() && psx_mod_read_word(C642_ANTI) == 0u; }
/* one group: Driver 1's words <-> ours; anything else (another exe) = left alone, logged once. Ours go in only when every word
 * is Driver 1's (all or nothing) */
/* C863 / C865 (Infrastructure #372 12.12., user probe 'd2 cities 77b' snaps 152829 / 153523, CHI_C863=1 runtime, default OFF):
 * a group whose words are each Driver 1's OR ours but not all the same (a rewind load re-applied the exe-plan words over part
 * of the group while MIRROR was on: snap 152611 'cull' = NNNooooo, = #371's C862) was 'left alone' for the rest of the session:
 * after MIRROR went off, NormalClip / near tiles / DrawWheelObject kept the mirrored sign in every later level -> the player's
 * car (Rio police in New York: wheels / flashes / body faces) and the chasers drew with inverted back-face culling. Now such a
 * group is healed word by word to the wanted state (want = MIRR for 'cull'); a word that is neither stays left alone. */
static int c863_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C863"); v = e && *e == '1'; } return v; }
static int c863_heal(const char* tag, const C642W* g, int n, int want) {
    for (int i = 0; i < n; i++) { uint32_t w = psx_mod_read_word(g[i].a); if (w != g[i].old && w != g[i].nw) return 0; }
    int k = 0;
    for (int i = 0; i < n; i++) {
        uint32_t to = want ? g[i].nw : g[i].old;
        if (psx_mod_read_word(g[i].a) != to) { psx_mod_write_code_word(g[i].a, to); k++; }
    }
    if (k) { fprintf(stdout, "driver.chicago: C863 C642 %s: %d mixed words healed to %s\n", tag, k, want ? "ours" : "Driver 1's"); fflush(stdout); }
    return 1;
}
static void c642_group(const char* tag, const C642W* g, int n, int want, int* warned) {
    int is_old = 1, is_new = 1;
    for (int i = 0; i < n; i++) {
        uint32_t w = psx_mod_read_word(g[i].a);
        if (w != g[i].old) is_old = 0;
        if (w != g[i].nw) is_new = 0;
    }
    if (is_old && is_new) return;
    if (!is_old && !is_new && c863_on() && c863_heal(tag, g, n, want)) return;   /* C863 (#372) */
    if (!is_old && !is_new) {
        if (!*warned) {
            *warned = 1;
            fprintf(stdout, "driver.chicago: C642 %s words are neither Driver 1's nor ours - left alone\n", tag);
        }
        return;
    }
    if (want && is_old) {
        for (int i = 0; i < n; i++) if (g[i].old != g[i].nw) psx_mod_write_code_word(g[i].a, g[i].nw);
        if (c642_log()) fprintf(stdout, "driver.chicago: C642 %s on\n", tag);
    } else if (!want && is_new) {
        for (int i = 0; i < n; i++) if (g[i].old != g[i].nw) psx_mod_write_code_word(g[i].a, g[i].old);
        if (c642_log()) fprintf(stdout, "driver.chicago: C642 %s back to Driver 1\n", tag);
    }
}
/* attract demo: MIRR off while it runs, back afterwards (Driver 1's demo start does not know the word) */
static int s_c642_demo_saved;
static void c642_demo(void) {
    if (c5_demo()) {
        if (psx_mod_read_word(C642_MIRR) != 0u) { s_c642_demo_saved = 1; psx_mod_write_word(C642_MIRR, 0u); }
    } else if (s_c642_demo_saved) {
        s_c642_demo_saved = 0;
        if (psx_mod_read_word(C642_MIRR) == 0u) psx_mod_write_word(C642_MIRR, 1u);
        fprintf(stdout, "driver.chicago: C642 MIRROR back after the attract demo\n");
    }
}
static void c642_apply(void) {
    static int w1, w2, w3;
    int m = chi_c642_mirr(), fx = m && psx_mod_read_word(C642_ANTI) == 0u;
    /* the dirty-RAM interpreter takes a call by the page of the function's ENTRY (C572): FUN_8003DF94 starts in page
     * 0x8003D000, its patched test sits in 0x8003E000 -> its entry word is re-written too (same value). Every other patched
     * word shares its function's entry page. */
    if (m && psx_mod_read_word(s_c642_cull[3].a) == s_c642_cull[3].old && psx_mod_read_word(0x8003DF94u) == 0x27BDFFD0u)
        psx_mod_write_code_word(0x8003DF94u, 0x27BDFFD0u);
    c642_group("cull", s_c642_cull, 8, m, &w1);
    c642_group("input", s_c642_input, 20, fx, &w2);
    c642_group("map", s_c642_map, 8, fx, &w3);
    static int w6;                                       /* ControlReplay starts in page 0x80059000, the words sit in 0x8005A000 */
    if (fx && psx_mod_read_word(s_c642_dir[0].a) == s_c642_dir[0].old && psx_mod_read_word(0x80059D94u) == 0x8F820ECCu)
        psx_mod_write_code_word(0x80059D94u, 0x8F820ECCu);
    c642_group("director", s_c642_dir, 4, fx, &w6);
    if (c663_on()) {                                     /* #225 C663: the default camera's look + the director's rotate */
        static int w7, w8;
        if (fx && psx_mod_read_word(s_c663_look[0].a) == s_c663_look[0].old && psx_mod_read_word(0x8003CFE8u) == 0x27BDFFB8u)
            psx_mod_write_code_word(0x8003CFE8u, 0x27BDFFB8u);
        c642_group("look (camera 0)", s_c663_look, 2, fx, &w7);
        c642_group("director rotate", s_c663_dir, 2, fx, &w8);
    }
    static int w4, w5;                                   /* full map: wrapper first / call sites last (and back the other way) */
    int fm = fx && psx_mod_read_word(0x800967E8u) != 0u && psx_mod_read_word(IN_FRONTEND) == 0u;
    if (fm) { c642_group("full-map wrapper", s_c642_cave, 57, 1, &w4); c642_group("full-map calls", s_c642_fmap, 9, 1, &w5); }
    else { c642_group("full-map calls", s_c642_fmap, 9, 0, &w5); c642_group("full-map wrapper", s_c642_cave, 57, 0, &w4); }
}
/* game frame (GlobalTimeStep hook, with c627_timestep): MIRR off in an attract demo from its first frame. The code words are
 * written at vblanks only (the cheat is chosen in the frontend: they are in place before the main loop FUN_8002360C starts). */
static void c642_timestep(void) {
    if (!c642_on()) return;
    c642_demo();
}
/* replay header bit 31 = MIRR (host side): a header the game wrote (saved replay loaded) wins, else it follows the word.
 * c642_hdr_pre() runs first in the vblank (before the #191 / #204 syncs write their bits), c642_hdr_vblank() after them; only
 * bit 31 is compared (nobody but the game and this sync writes it). */
static uint32_t s_c642_hdr_in, s_c642_hdr_last = 0xFFFFFFFFu;
static void c642_hdr_pre(void) { s_c642_hdr_in = psx_mod_read_word(0x80097644u); }
static void c642_hdr_vblank(void) {
    if (!c642_on() || psx_mod_read_word(0x800932C8u) != 0x8F87CC30u) return;   /* exe + mod plan in RAM */
    c642_demo();
    static int force = -1;                               /* test aid CHI_C642_FORCE=1 (gates): MIRR on from the boot (frontend) */
    if (force < 0) force = c5_env("CHI_C642_FORCE", 0) != 0;
    if (force && !c5_demo() && !s_c642_demo_saved && psx_mod_read_word(C642_MIRR) == 0u) psx_mod_write_word(C642_MIRR, 1u);
    uint32_t hdr = psx_mod_read_word(0x80097644u);
    if (!c5_demo()) {
        uint32_t hb = hdr & C642_HBIT, wb = psx_mod_read_word(C642_MIRR) != 0u ? C642_HBIT : 0u;
        if (hb != wb) {
            if (s_c642_hdr_last != 0xFFFFFFFFu && ((s_c642_hdr_in ^ s_c642_hdr_last) & C642_HBIT)) {   /* the game wrote it */
                psx_mod_write_word(C642_MIRR, hb ? 1u : 0u);
                fprintf(stdout, "driver.chicago: C642 replay header: MIRROR %s\n", hb ? "on" : "off");
            } else {                                                                                   /* the cheat changed */
                uint32_t prev = hdr;
                hdr ^= C642_HBIT;
                psx_mod_write_word(0x80097644u, hdr);
                if (s_c5_hdr_last == prev) s_c5_hdr_last = hdr;   /* the #191 / #204 syncs saw 'prev' as theirs: keep them in step */
            }
        }
    }
    s_c642_hdr_last = hdr;
    c642_apply();
}
