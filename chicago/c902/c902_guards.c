/* C902 (Infrastructure #401, 23.12.2026; audit devtest/infra401): log-only guards for two of Driver 1's unchecked limits.
 * CHI_C902=1 (runtime, default OFF); nothing is written to the guest. Host-only (a log; M8: a debug build's printf).
 *
 * 1. Primitive buffer: Driver 1's own overflow stop in SwapDrawBuffers FUN_800513D4 is gone (SPOOL_RESET reuses its words) and the drawers
 *    after the car pass have no size check (C901). At FUN_800513D4's entry the finished frame's context *0x80097530 = {+0 next free
 *    byte, +4 OT, +8 start} is still the current one, everything of the frame is in it. A line per new maximum of the level (steps of
 *    1 KB; every new maximum once past the end) and one each time a frame goes past the end after one that did not. Size: Driver 1's
 *    two buffers 0x800D8600 / 0x800F6600 = 0x1E000, any other start = the big ones (Extra draw distance / Nightmare / HELL) = 0x50000.
 * 2. Level heap: end 0x80097098 against its next owner, the mission file DTx.BIN at 0x801F8BBC (C760 / C827): one line per level start
 *    / change, 'LOW' below 2 KB, 'OVER' past it. build_package.py has the matching build check (heapcheck.py). */
#define C902_SWAP     0x800513D4u
#define C902_DTX      0x001F8BBCu
#define C902_HEAP_LOW 2048
static int c902_on(void) { static int v = -1; return c5_sw("CHI_C902", &v); }
static int c902_size(uint32_t start) {                       /* start = physical address of the buffer */
    return start == 0x000D8600u || start == 0x000F6600u ? 0x1E000 : 0x50000;
}
static void c902_swap_entry(struct CPUState* cpu, uint32_t address) {
    (void)cpu; (void)address;
    if (!c902_on()) return;
    static int32_t max, over, n_over; static uint32_t k_heap, k_lvl;
    uint32_t ctx = psx_mod_read_word(0x80097530u) & 0x1FFFFFFFu;
    if (ctx != 0x000BDFA4u && ctx != 0x000BE024u) return;    /* the game's two contexts only (FRONTEND has its own) */
    ctx |= 0x80000000u;
    uint32_t city = psx_mod_read_word(0x80096834u), mis = psx_mod_read_word(0x80096808u), heap = psx_mod_read_word(0x80097098u) & 0x1FFFFFFFu;
    uint32_t frame = psx_mod_read_word(0x800970D8u), lvl = city << 16 ^ mis ^ (uint32_t)chicago_active() << 31;
    if (heap != k_heap || lvl != k_lvl) {
        int32_t left = (int32_t)(C902_DTX - heap);
        k_heap = heap; k_lvl = lvl; max = 0; over = 0; n_over = 0;
        fprintf(stdout, "driver.chicago: C902 HEAP%s f%u city %u%s mission %u: end 0x%08X, %d B left before the mission file 0x801F8BBC\n",
                left < 0 ? " OVER" : left < C902_HEAP_LOW ? " LOW" : "", (unsigned)frame, (unsigned)city, chicago_active() ? " (D2)" : "",
                (unsigned)mis, (unsigned)(heap | 0x80000000u), (int)left);
    }
    uint32_t start = psx_mod_read_word(ctx + 8u) & 0x1FFFFFFFu;
    int32_t used = (int32_t)((psx_mod_read_word(ctx) & 0x1FFFFFFFu) - start), size = c902_size(start);
    int past = used > size, first = past && !over;
    over = past;
    if (first) n_over++;
    if (!(first && n_over <= 200) && !(used > max && (past || used >= max + 1024))) return;
    if (used > max) max = used;
    int cars = 0, cops = 0;
    for (uint32_t k = 0; k < 24u; k++) {                     /* car records 0x80098950 + 0x50 k: +1 control type (4 = police) */
        uint32_t t = psx_mod_read_byte(0x80098951u + 0x50u * k);
        cars += t != 0u; cops += t == 4u;
    }
    fprintf(stdout, "driver.chicago: C902 PRIM %s f%u city %u%s mission %u cars %d (police %d): %d of %d B, %d left%s\n",
            past ? "OVER" : "max", (unsigned)frame, (unsigned)city, chicago_active() ? " (D2)" : "", (unsigned)mis, cars, cops,
            (int)used, (int)size, (int)(size - used), size > 0x1E000 ? " (big buffers)" : "");
}
