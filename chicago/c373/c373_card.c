/* C373 (Infrastructure #119, 11.11.): Driver 1's own in-game memory-card dialogs (Save Replay, Undercover Save Game) drew
 * empty boxes. #included by driver_chicago.c (needs vram_put / gpu_get_vram_ptr).
 *
 * Cause (runner c373_card): Driver 1 draws the dialog text with its game font (tpage 0x3F = (960, 256), CLUT word
 * 0x80097684 from the rect 0x800976A4). Driver 1 itself put that CLUT at (976, 259), in the CLUT column 960..1023; our S1 /
 * S2 CLUT move (exe_patches.py, 20.10.) takes the level's CLUTs out of that column and the allocator now places the font
 * CLUT at (336, 243) (region A, y 240..255 x 320..511, free in play). MCARD.BIN's in-game card screen (init 0x800EC280(1)
 * keeps the level's font) clears / redraws that part of VRAM: at the first dialog the row (336, 243) reads all 0 (= every
 * texel transparent) -> boxes without text. Every city (the CLUT move applies to Driver 1's cities too), build-wip and
 * build-test alike. Driver 2's Save Game (#114) avoids it with MCARD's frontend init (0), which reloads the font + CLUT
 * at (976, 259).
 *
 * Fix (CHI_C373, default ON since #119's window; =0 off): at every game-level VSync (Driver 1's VSync 0x80079B00 called from
 * outside MCARD.BIN) the font CLUT row is copied; while MCARD.BIN's own VSync calls run in a level (the card screen), the
 * row is written back whenever it differs. Only the 16 texels of the font CLUT; after the save Driver 1's tail / C360's
 * card restore (#116, CHI_C360_CARD) put the rest of VRAM back. Host-only (M8): a PS1 version re-uploads the CLUT from
 * the FONT2.FNT copy with LoadImage in MCARD.BIN's draw loop (or moves the font CLUT out of the rows MCARD clears). */
#include "../c722/c722_card.c"                 /* C722 (#271): the apartment's CLUT rows after its card screen (CHI_C722_CARD) */
static int c373_on(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("CHI_C373"); on = !(e && *e == '0'); }
    return on;
}
const uint16_t* gpu_c777_rect(int x, int y, int w, int h);   /* C777 (#297, runtime gpu_render.c) */
static uint16_t s_c373_clut[16];
static uint32_t s_c373_word = 0xFFFFFFFFu, s_c373_fixes;
static int s_c373_in;
static void c373_vsync_entry(struct CPUState* cpu, uint32_t address) {
    (void)address;
    if (cpu) c722_card_vsync(cpu->gpr[31], cpu->gpr[4]);                          /* C722 (#271, default OFF) */
    if (!c373_on() || !cpu) return;
    if (psx_mod_read_word(0x800967C8u) != 0u || !psx_mod_game_started()) { s_c373_word = 0xFFFFFFFFu; s_c373_in = 0; return; }
    uint32_t w = psx_mod_read_word(0x80097684u) & 0xFFFFu;
    int x = (int)(w & 0x3Fu) * 16, y = (int)(w >> 6) & 511;
    uint32_t ra = cpu->gpr[31] & 0x1FFFFFFFu;
    int card = ra >= 0x000E6600u && ra < 0x000F3000u;
    /* C777 (#297, PSX_C777, default OFF): outside the card screen the row comes from its copy, which the runtime re-reads
     * (with the fence) only after a VRAM write that may touch it; the card screen (it writes VRAM) keeps the fenced pointer. */
    const uint16_t* row = (!card && x + 16 <= 1024) ? gpu_c777_rect(x, y, 16, 1) : NULL;
    if (!row) {
        uint16_t* v = gpu_get_vram_ptr();
        if (!v) return;
        if (x + 16 > 1024) return;
        row = v + (size_t)y * 1024u + (size_t)x;
    }
    if (card) {                                                      /* the card screen: MCARD.BIN's own VSync calls */
        if (w != s_c373_word) return;                                /* no copy of this level's CLUT (yet) */
        if (memcmp(row, s_c373_clut, sizeof s_c373_clut) != 0) {
            vram_put(x, y, 16, 1, s_c373_clut);
            if (s_c373_fixes++ < 4u || !s_c373_in)
                fprintf(stdout, "driver.chicago: C373 card screen: font CLUT (%d, %d) restored\n", x, y);
        }
        s_c373_in = 1;
        return;
    }
    if (s_c373_in) { s_c373_in = 0; return; }                        /* the first game VSync after the card screen: skip */
    int any = 0;
    for (int i = 0; i < 16; i++) any |= row[i];
    if (!any) return;                                                /* an empty row is never the font's CLUT */
    memcpy(s_c373_clut, row, sizeof s_c373_clut);
    s_c373_word = w;
}
