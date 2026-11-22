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
extern int dirty_ram_text_image_registered(void);

static int c209t_on(void) {
    static int v = -1;
    if (v < 0) { const char* e = getenv("CHI_C209T"); v = !(e && *e == '0'); }   /* default on (tested 06.11.) */
    return v;
}

/* every 30 vblanks after the game started: bless the table words RAM holds (cheap: ~2700 reads, a memcmp each) */
static void c209_textref_vblank(void) {
    static uint32_t n_vbl;
    static int last_held = -1, n_logs;
    if (!C209_TEXTREF_N || !c209t_on() || !psx_mod_game_started() || !dirty_ram_text_image_registered()) return;
    if ((n_vbl++ % 30u) != 0u) return;
    int held = 0;
    for (int i = 0; i < C209_TEXTREF_N; i++) {
        uint32_t a = k_c209_textref[i][0] & 0x1FFFFFFFu, w = k_c209_textref[i][1];
        if (psx_mod_read_word(0x80000000u | a) != w) continue;
        uint8_t b[4] = { (uint8_t)w, (uint8_t)(w >> 8), (uint8_t)(w >> 16), (uint8_t)(w >> 24) };
        dirty_ram_text_bless(a, b, 4u);
        held++;
    }
    if (held != last_held && n_logs < 4) {
        n_logs++;
        fprintf(stdout, "driver.chicago: C209T text reference: %d of %d patched exe words held by RAM, blessed\n",
                held, C209_TEXTREF_N);
        last_held = held;
    }
}
