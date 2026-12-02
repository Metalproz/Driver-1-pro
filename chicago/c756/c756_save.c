/* C756 (Infrastructure #275, 29.11., user via Strategy: 'if I play a Driver 1 mission and save, then a Driver 2 mission and save,
 * does it overwrite the Driver 1 mission? when saving, both must always be saved'; user go for the combined save, constraint: the
 * file must not grow). #included at the end of chicago/u2/u2_story2.c (uses s2_savebuf, S2_SAVE_OFF / MAGIC, s2_ladder_of).
 *
 * Driver 1's game save (1 card block: 0x200 header + 0x1E00 data): the data is the block 0x800868DC..0x80086EBB (0x5E0: the
 * 16-byte ladder header {progress, step, city, counter} + the four high-score tables) and its byte-sum checksum at +0x5E0.
 * MCARD.BIN's save copy (0x800E85F0, 'addiu t0, s3, 0x5E0') copies only those 0x5E4 bytes into its buffer *0x800ED86C
 * (0x8010C600) and writes the whole 0x1E00 from it: bytes 0x5E4..0x1DFF are stale buffer contents (the user's own save of
 * 29.11. 14:28: 5282 non-zero garbage bytes there). Driver 1's load takes the ladder header (Undercover start 0x80024C88) and the
 * checksummed block; nothing reads the tail.
 * Before (C351, #114): a Driver 2 Save Game = the LIVE block (whose ladder header a Driver 2 New Game has reset) + 'U2SV' written
 * at +0x100 = over the Trailblazer score rows, checksum not updated; a Driver 1 save after a Driver 2 load copies 0x5E4 bytes and
 * so drops the 'U2SV' at +0x100.
 * CHI_C756=1 (runtime, default OFF): every save carries BOTH progresses in the same single block:
 *  - the Driver 2 part = 'U2SV' v1 {magic, 1, next, finished, ladder, check} = 24 bytes at data +0x600 (the unused tail);
 *    Driver 1's 0x5E4 bytes stay Driver 1's own (scores intact, checksum valid) -> a vanilla Driver 1 reads it as a normal save;
 *  - Driver 2 Save Game: the Driver 1 ladder header = the session's Driver 1 progress (the last Driver 1 file loaded, the flat
 *    of a Driver 1 game in this session) when there is one, checksum recomputed;
 *  - Driver 1 Save Game (the flat's card screen) and Driver 2 Save Game (its card screen, flagged by the save fill): the D2 part
 *    written into MCARD's buffer tail (MCARD copies only 0x5E4 bytes from the source in both cases and writes the 0x1E00 buffer);
 *  - any load (Driver 1 or Driver 2) records both parts of the file for the next save. Old files (+0x100) still load (scan).
 * Limits: a part the session never saw (no Driver 1 load / flat, or no Driver 2 save / load) is written as the session has it
 * (Driver 1: the live header; Driver 2: no 'U2SV'); the file being overwritten is not read back.
 * M8 (PS1-native): card data only (the same one block); the session copy (16 + 24 bytes) is host memory here -> a PS1 path keeps
 * those 40 bytes in a guest RAM word area and the tail write is ~10 guest words in the card-screen path. */
static int c756_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C756"); v = e && *e == '1'; } return v; }
#define C756_OFF 0x600u                     /* the Driver 2 part in the data block (after Driver 1's 0x5E4 bytes) */
#define C756_LBUF 0x800A0CF0u               /* Driver 1's load buffer (C48 / C710) */
static uint32_t s756_lad[4]; static int s756_have_lad;
static uint32_t s756_d2[3]; static int s756_have_d2;
static uint32_t s756_flag_prev, s756_tailw;
static uint32_t s756_pend, s756_pend_away, s756_pend_seen;   /* a Driver 2 save's card screen is coming / running */
static void c756_u2sv(uint32_t* w) {
    w[0] = S2_SAVE_MAGIC; w[1] = 1u; w[2] = s756_d2[0]; w[3] = s756_d2[1]; w[4] = s756_d2[2];
    w[5] = (w[0] ^ w[1] ^ w[2] ^ w[3] ^ w[4]) + 0x114u;
}
static int c756_lad_ok(const uint32_t* l) { return l[0] <= 0x80u && l[1] < 0x400u && l[2] < 8u; }
static void c756_set_d2(int next, int fin, const char* why) {
    int lp = s2_ladder_of(next);
    s756_d2[0] = (uint32_t)next; s756_d2[1] = (uint32_t)fin; s756_d2[2] = (uint32_t)(lp < 0 ? 0 : lp); s756_have_d2 = 1;
    fprintf(stdout, "driver.chicago: C756 Driver 2 position: next mission %d%s (%s)\n", next, fin ? " finished" : "", why); fflush(stdout);
}
static void c756_set_lad(const uint32_t* l, const char* why) {
    if (!c756_lad_ok(l)) return;
    if (s756_have_lad && !memcmp(s756_lad, l, sizeof s756_lad)) return;
    memcpy(s756_lad, l, sizeof s756_lad); s756_have_lad = 1;
    fprintf(stdout, "driver.chicago: C756 Driver 1 progress: ladder {%u, %u, %u, %u} (%s)\n", (unsigned)l[0], (unsigned)l[1], (unsigned)l[2], (unsigned)l[3], why); fflush(stdout);
}
/* a valid 'U2SV' v1 at exactly this address */
static int c756_u2sv_at(uint32_t a, int* next, int* fin) {
    if (psx_mod_read_word(a) != S2_SAVE_MAGIC) return 0;
    uint32_t w[6];
    for (int i = 0; i < 6; i++) w[i] = psx_mod_read_word(a + 4u * (uint32_t)i);
    if (w[1] == 1u && w[5] == (w[0] ^ w[1] ^ w[2] ^ w[3] ^ w[4]) + 0x114u && s2_ladder_of((int)w[2]) >= 0) { *next = (int)w[2]; *fin = (int)w[3]; return 1; }
    return 0;
}
/* the Driver 2 part of a 0x1E00 data block in RAM: #282 r2: ONLY at C756's +0x600 or #114's old +0x100 (r1 scanned the whole
 * block and took the first valid one: a stale copy elsewhere in the tail, e.g. +0x800 after a load, could have been read) */
static int c756_find_u2sv(uint32_t base, int* next, int* fin) {
    return c756_u2sv_at(base + C756_OFF, next, fin) || c756_u2sv_at(base + S2_SAVE_OFF, next, fin);
}
/* a load: FRONTEND copies only Driver 1's 0x5E4 bytes into its buffer 0x800A0CF0 (as MCARD's save copies only those); the whole
 * file (with the tail) is still in MCARD's buffer *0x800ED86C -> 'U2SV' there when that buffer holds the same file (same header) */
static int c756_load_find(int* next, int* fin) {
    if (!c756_on()) return 0;
    uint32_t b = psx_mod_read_word(0x800ED86Cu) & 0x1FFFFFFFu;
    if (b < 0x10000u || b + 0x1E00u > 0x200000u || psx_mod_read_word(0x800E85F0u) != 0x266805E0u) return 0;
    static const uint32_t lb[2] = { C756_LBUF, 0x800A083Cu };   /* Driver 1's load buffer (C710) / the D2 load stub's */
    for (int k = 0; k < 2; k++) {
        int same = 1;
        for (uint32_t i = 0; i < 16u; i += 4u) if (psx_mod_read_word(0x80000000u | (b + i)) != psx_mod_read_word(lb[k] + i)) same = 0;
        if (same) return c756_find_u2sv(0x80000000u | b, next, fin);
    }
    { static int lg; if (lg++ < 4) { fprintf(stdout, "driver.chicago: C756 load: MCARD buffer %08X head %08X %08X, load buffers %08X / %08X: no match\n", (unsigned)b,
          (unsigned)psx_mod_read_word(0x80000000u | b), (unsigned)psx_mod_read_word(0x80000000u | (b + 4u)), (unsigned)psx_mod_read_word(lb[0]), (unsigned)psx_mod_read_word(lb[1])); fflush(stdout); } }
    return 0;
}
/* Driver 2 Save Game (after s2_savebuf_fill's own fill) */
static uint32_t s756_base_lad[4]; static int s756_have_base;   /* #282 r2: the D2 save buffer's own (live) ladder header */
static void c756_d2_save(int next, int finished) {
    if (!c756_on()) return;
    for (int i = 0; i < 4; i++) s756_base_lad[i] = psx_mod_read_word(s2_savebuf + 4u * (uint32_t)i);
    s756_have_base = 1;
    for (uint32_t k = 0; k < 24u; k += 4u)                 /* +0x100: Driver 1's score rows back (the live block's) */
        psx_mod_write_word(s2_savebuf + S2_SAVE_OFF + k, psx_mod_read_word(0x800868DCu + S2_SAVE_OFF + k));
    if (s756_have_lad) for (int i = 0; i < 4; i++) psx_mod_write_word(s2_savebuf + 4u * (uint32_t)i, s756_lad[i]);
    uint32_t sum = 0;
    for (uint32_t k = 0; k < 0x5E0u; k++) sum += psx_mod_read_byte(s2_savebuf + k);
    psx_mod_write_word(s2_savebuf + 0x5E0u, sum);
    c756_set_d2(next, finished, "Driver 2 save");
    s756_pend = 1u;                                         /* MCARD copies only 0x5E4 bytes: the tail goes into its buffer */
    uint32_t w[6]; c756_u2sv(w);
    for (int i = 0; i < 6; i++) psx_mod_write_word(s2_savebuf + C756_OFF + 4u * (uint32_t)i, w[i]);
    fprintf(stdout, "driver.chicago: C756 Driver 2 save: Driver 1 ladder {%u, %u, %u} (%s), U2SV next %d at +0x%X, checksum %08X\n",
            (unsigned)psx_mod_read_word(s2_savebuf), (unsigned)psx_mod_read_word(s2_savebuf + 4u), (unsigned)psx_mod_read_word(s2_savebuf + 8u),
            s756_have_lad ? "session's Driver 1 progress" : "live: no Driver 1 progress seen", next, (unsigned)C756_OFF, (unsigned)sum);
    fflush(stdout);
}
/* Driver 2 Load: the Driver 1 part of the same file */
static void c756_d2_load(int ok, int next, int fin) {
    if (!c756_on()) return;
    uint32_t l[4]; for (int i = 0; i < 4; i++) l[i] = psx_mod_read_word(C756_LBUF + 4u * (uint32_t)i);
    c756_set_lad(l, "Driver 2 load, the file's Driver 1 part");
    if (ok) c756_set_d2(next, fin, "Driver 2 load");
}
/* #282 r2: the file a save is about to OVERWRITE (Strategy 30.11.: 'missing part kept from the overwritten / last loaded file').
 * MCARD never reads the block it overwrites. Its globals name the target: card port 0x800EF13C, the block cursor 0x800EF140
 * (the save routine 0x800E9CE0 overwrites exactly that block), its directory record 0x800EE938 + port * 0x404 + block * 0x44
 * (file name; +0x43 bit 0 = occupied, MCARD's own test 0x800EA02C). For an occupied Driver file the parts are read from the
 * host's card file (the runtime writes every card write through to cardN.mcd in the memory card folder, c288_save_path's dir):
 * the Driver 1 ladder header when the file's 0x5E0 byte sum is valid, the Driver 2 part only at +0x600 / +0x100.
 * M8 (host-only read): a PS1 path calls libmcrd MemCardReadFile(port << 4, name, MCARD's verify buffer 0x8010E600, 0x200, 0x800)
 * + MemCardSync from an MCARD.BIN patch at the overwrite (0x800EA118, after 'Overwrite block?' Yes), as MCARD's own load does
 * (0x800E9918); the verify buffer is free until MCARD's read-back after its write. */
static uint32_t s756_tgt_lad[4], s756_tgt_d2[3]; static int s756_tgt_have_lad, s756_tgt_have_d2;
static char s756_tgt_key[48]; static uint32_t s756_vs, s756_tgt_last;   /* VSync count / the last card-screen call */
static uint32_t s756_tgt_port = 0xFFFFFFFFu, s756_tgt_blk; static int s756_tgt_active;   /* the block read in this card screen / it is the target now */
static uint8_t s756_card[0x20000];
static void c756_target_update(void) {
    uint32_t port = psx_mod_read_word(0x800EF13Cu), blk = psx_mod_read_word(0x800EF140u);
    char key[48] = "", name[21] = "";
    if (port < 2u && blk < 15u) {
        uint32_t rec = 0x800EE938u + port * 0x404u + blk * 0x44u;
        if (psx_mod_read_byte(rec + 0x43u) & 1u) {
            for (int i = 0; i < 20; i++) name[i] = (char)psx_mod_read_byte(rec + (uint32_t)i);
            name[20] = 0;
            if (!strncmp(name, "BASLUS-00842", 12)) snprintf(key, sizeof key, "%u:%s", (unsigned)port, name);
        }
    }
    /* a new card screen = a freshly loaded MCARD.BIN (reloaded from the CD for every card screen): its unused 'Save
     * configuration:' text word (mode 3 has no caller) carries our mark while this screen runs -> each file read once per screen */
    if (psx_mod_read_word(0x800E6650u) != 0x36353743u) {                 /* 'C756' */
        s756_tgt_key[0] = 0; s756_tgt_active = 0; s756_tgt_port = 0xFFFFFFFFu; psx_mod_write_word(0x800E6650u, 0x36353743u);
    }
    s756_tgt_last = s756_vs;
    if (!key[0]) {   /* a free / foreign block: no target, EXCEPT the block read in this screen turning free = MCARD rewriting it
                      * (an overwrite frees + recreates the file before its data write, #282 r2 run 045700) */
        s756_tgt_active = s756_tgt_key[0] && port == s756_tgt_port && blk == s756_tgt_blk;
        return;
    }
    s756_tgt_active = 1;
    if (!strcmp(key, s756_tgt_key)) return;     /* the same target in this card screen: read ONCE (a re-read while MCARD writes
                                                 * that very file saw it half-written and dropped the kept part, #282 r2 run 044618) */
    int changed = 1;
    snprintf(s756_tgt_key, sizeof s756_tgt_key, "%s", key); s756_tgt_have_lad = s756_tgt_have_d2 = 0;
    s756_tgt_port = port; s756_tgt_blk = blk;
    char path[1100]; snprintf(path, sizeof path, "%s", c288_save_path());
    char* sl = strrchr(path, '/'); if (sl) *sl = 0;
    snprintf(path + strlen(path), sizeof path - strlen(path), "/card%u.mcd", (unsigned)port + 1u);
    FILE* f = fopen(path, "rb");
    size_t n = f ? fread(s756_card, 1, sizeof s756_card, f) : 0; if (f) fclose(f);
    int fb = -1;
    for (int i = 1; i < 16 && n == sizeof s756_card; i++) {
        const uint8_t* d = s756_card + 0x80 * i;
        if ((d[0] | d[1] << 8 | d[2] << 16 | (uint32_t)d[3] << 24) == 0x51u && !strncmp((const char*)d + 0x0A, name, 20)) { fb = i; break; }
    }
    if (fb > 0) {
        const uint8_t* d = s756_card + 0x2000 * fb + 0x200;
        uint32_t w[0x190], sum = 0;                         /* data 0..0x640: the ladder block, +0x100 and +0x600 parts */
        for (int i = 0; i < 0x190; i++) w[i] = d[4 * i] | d[4 * i + 1] << 8 | d[4 * i + 2] << 16 | (uint32_t)d[4 * i + 3] << 24;
        for (int k = 0; k < 0x5E0; k++) sum += d[k];
        if (sum == w[0x5E0 / 4] && c756_lad_ok(w)) { memcpy(s756_tgt_lad, w, sizeof s756_tgt_lad); s756_tgt_have_lad = 1; }
        static const uint32_t offs[2] = { C756_OFF, S2_SAVE_OFF };
        for (int k = 0; k < 2 && !s756_tgt_have_d2; k++) {
            const uint32_t* u = w + offs[k] / 4u;
            if (u[0] == S2_SAVE_MAGIC && u[1] == 1u && u[5] == (u[0] ^ u[1] ^ u[2] ^ u[3] ^ u[4]) + 0x114u && s2_ladder_of((int)u[2]) >= 0) {
                s756_tgt_d2[0] = u[2]; s756_tgt_d2[1] = u[3]; s756_tgt_d2[2] = u[4]; s756_tgt_have_d2 = 1;
            }
        }
    }
    if (changed) {
        fprintf(stdout, "driver.chicago: C756 overwrite target port %u block %u '%s': %s, Driver 1 ladder %s {%u, %u, %u}, Driver 2 part %s (next %d)\n",
                (unsigned)port, (unsigned)blk, name, fb > 0 ? "read from the card file" : "NOT found in the card file",
                s756_tgt_have_lad ? "valid" : "none", (unsigned)s756_tgt_lad[0], (unsigned)s756_tgt_lad[1], (unsigned)s756_tgt_lad[2],
                s756_tgt_have_d2 ? "found" : "none", s756_tgt_have_d2 ? (int)s756_tgt_d2[0] : 0);
        fflush(stdout);
    }
}
/* every VSync (c722_card.c's entry, c373's hook): loads in the frontend, the Driver 1 flat, its card screen */
/* the card screen of a game save (MCARD mode code 3): the D2 part into MCARD's save buffer tail (MCARD writes 0x1E00 from it).
 * #282 r2: (1) the D2 part = the session's, else the overwritten file's, else none; (2) every other 'U2SV' word in the tail
 * (0x5E4..0x1E00) is cleared: the buffer still holds the last LOADED file image (MCARD's load reads header + data to the buffer
 * start, its save writes the data from the buffer start, so the loaded file's +0x600 sat at +0x800 of the next save = r1's second
 * copy); (3) a Driver 2 save with no Driver 1 progress in the session takes the overwritten file's ladder header (checksum redone). */
static int c756_mcard_tail(const char* who, int d2save) {
    if (psx_mod_read_word(0x800EF144u) != 3u) return 0;       /* 'Save game' only (not replays / hi-scores) */
    uint32_t b = psx_mod_read_word(0x800ED86Cu) & 0x1FFFFFFFu;
    if (b < 0x10000u || b + 0x1E00u > 0x200000u) return 0;
    b |= 0x80000000u;
    c756_target_update();
    const uint32_t* d2 = s756_have_d2 ? s756_d2 : ((s756_tgt_active && s756_tgt_have_d2) ? s756_tgt_d2 : NULL);
    uint32_t w[6] = { 0 };
    if (d2) { w[0] = S2_SAVE_MAGIC; w[1] = 1u; w[2] = d2[0]; w[3] = d2[1]; w[4] = d2[2]; w[5] = (w[0] ^ w[1] ^ w[2] ^ w[3] ^ w[4]) + 0x114u; }
    int put = 0, scrub = 0;
    for (uint32_t k = 0x5E4u; k + 4u <= 0x1E00u; k += 4u)
        if ((k != C756_OFF || !d2) && psx_mod_read_word(b + k) == S2_SAVE_MAGIC) { psx_mod_write_word(b + k, 0u); scrub++; }
    if (d2) for (int i = 0; i < 6; i++) if (psx_mod_read_word(b + C756_OFF + 4u * (uint32_t)i) != w[i]) { psx_mod_write_word(b + C756_OFF + 4u * (uint32_t)i, w[i]); put = 1; }
    int lad = 0;
    if (d2save && s756_have_base) {
        const uint32_t* L = s756_have_lad ? s756_lad : ((s756_tgt_active && s756_tgt_have_lad) ? s756_tgt_lad : s756_base_lad);
        for (int i = 0; i < 4; i++) if (psx_mod_read_word(s2_savebuf + 4u * (uint32_t)i) != L[i]) { psx_mod_write_word(s2_savebuf + 4u * (uint32_t)i, L[i]); lad = 1; }
        if (lad) { uint32_t sum = 0; for (uint32_t k = 0; k < 0x5E0u; k++) sum += psx_mod_read_byte(s2_savebuf + k); psx_mod_write_word(s2_savebuf + 0x5E0u, sum); }
    }
    if ((put || scrub || lad) && s756_tailw++ < 12u) {
        fprintf(stdout, "driver.chicago: C756 %s save: Driver 2 part %s%s, %d stale U2SV cleared%s\n", who,
                d2 ? (s756_have_d2 ? "the session's" : "the overwritten file's") : "none", d2 ? "" : " (nothing to keep)", scrub,
                lad ? (s756_have_lad ? ", ladder = session's" : (s756_tgt_active && s756_tgt_have_lad) ? ", ladder = the overwritten file's" : ", ladder = live") : "");
        if (put) fprintf(stdout, "driver.chicago: C756 %s save: U2SV next %d into the card buffer %08X +0x%X\n", who, (int)d2[0], (unsigned)b, (unsigned)C756_OFF);
        fflush(stdout);
    }
    return 1;
}
static int c756_flat(void) {                           /* the Driver 1 flat (C722 / C728's test, any mission word) */
    uint32_t pbn = psx_mod_read_word(0x801D3150u) & 0x1FFFFFFFu;
    return psx_mod_read_word(0x801CAEA0u) == 0x30620008u && psx_mod_read_byte(0x800967BCu) == 1u && psx_mod_read_word(0x800967C8u) == 0u
        && pbn > 0x10000u && pbn < 0x200000u;
}
static uint32_t s756_fw = 0xFFFFFFFFu, s756_still;
static void c756_vsync(uint32_t ra) {
    if (!c756_on() || !psx_mod_game_started()) return;
    s756_vs++;
    uint32_t flag = psx_mod_read_word(0x800967F0u);
    if (flag == 1u && psx_mod_read_word(IN_FRONTEND) != 0u) {   /* a file loaded (Driver 1 / 2 Load): its header, each time it changes */
        uint32_t l[4]; for (int i = 0; i < 4; i++) l[i] = psx_mod_read_word(C756_LBUF + 4u * (uint32_t)i);
        static uint32_t last[4] = { 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu };
        int changed = memcmp(last, l, sizeof last) != 0; memcpy(last, l, sizeof last);
        if (changed && l[0] != 0xFFFFFFFFu && c756_lad_ok(l)) {
            c756_set_lad(l, "file loaded");
            int nx, fn; if (c756_load_find(&nx, &fn) || c756_find_u2sv(C756_LBUF, &nx, &fn)) c756_set_d2(nx, fn, "file loaded, its U2SV");   /* #282: the file image first */
        }
    }
    s756_flag_prev = flag;
    {   /* a Driver 2 Save Game's card screen in a level: Driver 2's 'Mission Complete' menu up with its cursor on 'Save Game'
         * (row 1; Save Replay = row 5 never matches) while MCARD.BIN runs (its own VSync calls) */
        uint32_t r0 = ra & 0x1FFFFFFFu;
        if (s756_pend && s2_menu_kind == 1 && psx_mod_read_word(0x80096F08u) == 1u && (int32_t)ra != 0
            && r0 >= 0x000E6600u && r0 < 0x000F3000u && psx_mod_read_word(0x800E85F0u) == 0x266805E0u)
            c756_mcard_tail("Driver 2", 1);
        if (psx_mod_read_word(IN_FRONTEND) != 0u) s756_pend = 0;
    }
    if (!c756_flat()) { s756_still = 0; return; }
    if ((int32_t)ra == 0) return;
    uint32_t r = ra & 0x1FFFFFFFu, fw = psx_mod_read_word(0x8009707Cu);   /* the flat's frame word stands still in the card screen */
    s756_still = fw == s756_fw ? s756_still + 1u : 0u; s756_fw = fw;
    int card = s756_still >= 10u && r >= 0x000E6600u && r < 0x000F3000u && psx_mod_read_word(0x800E85F0u) == 0x266805E0u;   /* MCARD's save copy resident */
    if (!card) {                                            /* the Driver 1 flat: its live progress (the header Driver 1 saves) */
        uint32_t l[4] = { psx_mod_read_word(0x800967E0u), psx_mod_read_word(0x800868E0u), psx_mod_read_word(0x80096F90u), psx_mod_read_word(0x800977E8u) };
        c756_set_lad(l, "Driver 1 flat");
        return;
    }
    c756_mcard_tail("Driver 1", 0);                         /* card screen in the flat = Driver 1's Save Game: MCARD's buffer tail
                                                             * (#282 r2: also without a session D2 part: the overwritten file's, stale copies cleared) */
}
