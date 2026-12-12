/* c209_textref.c - C209 (Infrastructure #39, 06.11.): patched exe words into the text guard's reference.
 * #included by driver_chicago.c (no CMake change); runs from its always-on vblank (driver.model-table).
 *
 * The runtime runs a recompiled function natively only while guest RAM over its code ranges equals the guard's
 * reference image (memory.c dirty_ram_text_native_ok_ranges_from); otherwise the dirty-RAM interpreter runs it, one
 * instruction per dispatch for clean game text. Test copies arm the reference from the local recompiler input
 * (game.toml exe = disc/SLUS_008.42 = the patched exe the code was generated from). End-user installs (probe folders,
 * the playable copy, releases) carry no loose exe: the reference comes from the disc's STOCK SLUS_008.42, so every
 * function holding one of our 2718 patched words (physics, drawing, Chicago engine, Extra draw) was interpreted:
 * user desktop 4.6 M interpreter dispatches per second and the emulation thread ~2x as busy as in the test copies
 * (Chicago, CPU 250 %: 44 % -> 86 %), the laptop's guest code ~85 % of a core at CPU 100 %.
 *
 * Fix: chicago/c209_textref.py writes c209_textref.inc = (address, patched word) for every word where the recompiler
 * input differs from the stock exe (our patches only, no disc bytes; not in git). Once guest RAM holds exactly that
 * word it is blessed into the reference (dirty_ram_text_bless), so the reference equals the recompiler input, as in the
 * test copies. A word RAM does not hold (a plugin code word rewritten at runtime, a stale table) is left alone: it
 * stays interpreted, as before. With a local exe the reference already holds every word (bless = no-op).
 * Host-only (M8 list): a PS1 runs the patched exe from the disc image directly. CHI_C209T=0: off. */

#if defined(__has_include)
#if __has_include("c209_textref.inc")
#include "c209_textref.inc"
#define C209_TEXTREF_N ((int)(sizeof k_c209_textref / sizeof k_c209_textref[0]))
#endif
#endif
#ifndef C209_TEXTREF_N
#define C209_TEXTREF_N 0
static const uint32_t k_c209_textref[1][2] = {{0u, 0u}};
#endif

extern void dirty_ram_text_bless(uint32_t phys, const uint8_t *bytes, uint32_t len);
extern int dirty_ram_text_recheck_pages(void);   /* C809 (#328): runtime memory.c */
/* C809 (#328; CHI_C809_PAGES=1, default OFF): after each blessing pass, re-open text pages whose 4096 bytes equal the
 * reference again (runtime dirty_ram_text_recheck_pages: modified / dirty / diverged bits cleared only for such pages =
 * the state of a never-written page). Saves the per-dispatch range memcmp on every function of those pages. */
static int c809_pages_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C809_PAGES"); v = e && e[0] == '1'; }
    return v;
}
extern int dirty_ram_text_image_registered(void);

static int c209t_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C209T"); v = !(e && *e == '0'); }   /* default on (tested 06.11.) */
    return v;
}

/* C809 (Infrastructure #328, 06.12.; CHI_C809_TR=1, default OFF): the table of THIS package's recompiler input.
 * c209_textref.inc is generated from the SHARED disc exe; a probe built from its own exe (CHI_PATCHED_EXE with opt-in groups,
 * probe 74: 68 more words in the world renderer pages 0x80030000-0x8003B000 + caves) left those words unblessed in end-user
 * installs, so every function holding one ran in the dirty-RAM interpreter, one instruction per dispatch: laptop S0d Havana
 * police chase 110-160k interpreted instructions and 22-57k dispatches per game frame (test copies, which carry the exe:
 * 60-70k / 3.5k), guest 18-20 ms per vblank > the 16.7 ms budget. build_package.py writes assets/c809_textref.bin
 * ('C809', u32 n, n x (address, word)) from the exe it checks the engine patches against = the exe the native code was
 * generated from. With the switch on and the file present, that table replaces the compiled one (same blessing rule:
 * only words RAM holds exactly). The reference only decides native vs interpreter for the same bytes (bit-exact). */
static uint32_t (*s_c809_tab)[2];
static int s_c809_n = -1;
static int c809_tr_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C809_TR"); v = e && e[0] == '1'; }
    return v;
}
static void c809_tr_load(void) {
    if (s_c809_n >= 0) return;
    s_c809_n = 0;
    FILE* f = fopen("mods/packages/driver.chicago/0.1.0/assets/c809_textref.bin", "rb");
    if (!f) { fprintf(stdout, "driver.chicago: C809 text reference: no assets/c809_textref.bin, compiled table kept\n"); return; }
    uint8_t h[8];
    uint32_t n = 0;
    if (fread(h, 1, 8, f) == 8 && memcmp(h, "C809", 4) == 0)
        n = (uint32_t)h[4] | ((uint32_t)h[5] << 8) | ((uint32_t)h[6] << 16) | ((uint32_t)h[7] << 24);
    if (n > 0u && n <= 65536u) {
        s_c809_tab = (uint32_t (*)[2])malloc((size_t)n * 8u);
        if (s_c809_tab && fread(s_c809_tab, 8, n, f) == n) s_c809_n = (int)n;   /* little-endian pairs, as written */
        else { free(s_c809_tab); s_c809_tab = NULL; }
    }
    fclose(f);
    fprintf(stdout, "driver.chicago: C809 text reference from the package: %d words (compiled table %d)\n", s_c809_n, C209_TEXTREF_N);
}

/* every 30 vblanks after the game started: bless the table words RAM holds (cheap: ~2700 reads, a memcmp each) */
static void c209_textref_vblank(void) {
    static uint32_t n_vbl;
    static int last_held = -1, n_logs;
    if (c809_tr_on()) c809_tr_load();
    const uint32_t (*tab)[2] = s_c809_n > 0 ? (const uint32_t (*)[2])s_c809_tab : k_c209_textref;
    int tab_n = s_c809_n > 0 ? s_c809_n : C209_TEXTREF_N;
    if (!tab_n || !c209t_on() || !psx_mod_game_started() || !dirty_ram_text_image_registered()) return;
    if ((n_vbl++ % 30u) != 0u) return;
    int held = 0;
    for (int i = 0; i < tab_n; i++) {
        uint32_t a = tab[i][0] & 0x1FFFFFFFu, w = tab[i][1];
        if (psx_mod_read_word(0x80000000u | a) != w) continue;
        uint8_t b[4] = { (uint8_t)w, (uint8_t)(w >> 8), (uint8_t)(w >> 16), (uint8_t)(w >> 24) };
        dirty_ram_text_bless(a, b, 4u);
        held++;
    }
    if (c809_pages_on()) {
        static int n_rl;
        int re = dirty_ram_text_recheck_pages();
        if (re && n_rl < 6) {
            n_rl++;
            fprintf(stdout, "driver.chicago: C809 text pages back in sync with the reference: %d re-opened\n", re);
        }
    }
    if (held != last_held && n_logs < 4) {
        n_logs++;
        fprintf(stdout, "driver.chicago: C209T text reference: %d of %d patched exe words held by RAM, blessed%s\n",
                held, tab_n, s_c809_n > 0 ? " (C809 package table)" : "");
        last_held = held;
    }
}
