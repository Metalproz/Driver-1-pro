/* C907 (Infrastructure #408, CHI_C907=1 runtime, default OFF): a slot saved after some play loads in a fresh session.
 * Guest-memory blocks are handed out when a feature first needs them. After the city's set-up that is: the city's special car
 * (20480), the first parked / left car (768), the far car models' copies (576 +), the first drowning (32), the first park of the
 * own car (368), RETURN TO FAULTS (128), the GTA view (864), the pause map (131072 + 256, 512, DMA 384), and in the menus the
 * cheat page's labels. Their order depends on what the player does, so such a slot never matched a new session (C466).
 * On such a load every block of the slot is identified (its mark, the guest word that points at it, or its size) and paired with
 * this session's block of the same owner; what this session has not taken yet is taken now. The slot's copy in host memory is
 * then moved to this session's addresses: whole words 0x9Fxxxxxx where addresses can stand (c907_words) and the
 * lui + low half pairs of the plugin's code words. The session itself is not changed, so rewind and its own slots go on as before
 * (they match block for block and never come here). Refused as before: another city, or any block that is not identified.
 * CHI_C907_CAR=1 (#413, runtime, default OFF): also the blocks of a car from another set (car pack): its models, its texture page,
 * the damage rows (3072) and Driver 2's damage kinds (1536). Without it a slot saved in such a car loads only in a session that
 * has already driven one. C616 then finds the car itself by the model in the block.
 * CHI_C907_XD=1 (#413, runtime, default OFF): a slot saved with the other setting of 'Extra draw distance' is refused (-3 = saved with it
 * on, -4 = off). A Driver 2 city has its own level pair for Extra draw (C101); the loaded state would go on reading the other pair.
 * Also a multiplayer map's slot is known by its map alone: day / night and the start point may differ, as in the cities.
 * CHI_C907_PAINT=1 (#413, runtime, default OFF; needs C869): the chosen paint is host state (s_c9_v) and Restart reads the car's first page
 * again, so after a load the paint is taken from the loaded state's own palettes in VRAM (else: that page in the base colour, the other painted).
 * Host-only (M8: no guest-memory mod blocks and no slots on the PS1). */
extern int (*psx_c907_fit_cb)(const uint8_t* rec, uint32_t rec_len, uint8_t* sram, uint8_t* spad, uint8_t* cpu, uint32_t cpu_len,
                              uint8_t** mod, uint32_t* mod_len);
extern int psx_c907_equal;   /* 1 = the slot's block list equals this session's, but another session wrote it: only the owners are in question */
extern uint32_t psx_c907_dir(uint32_t i, uint32_t* kind, uint32_t* start, uint32_t* size);
extern uint32_t psx_mod_memory_snapshot(const uint8_t** data);
extern uint8_t* memory_get_ram_ptr(void);
void chi_c907_c204(uint32_t a, uint32_t size, uint32_t id);
uint32_t chi_c907_c204_blk(void);
void chi_c907_c204_loaded(void);
void chi_c907_c496(void);
uint32_t chi_c907_c204_id(uint32_t a);

#define C907_MAX 1024u
typedef struct { uint32_t kind, start, size, id, to; } C907B;   /* to: this session's index + 1, 0 = the slot's only */
static uint32_t c907_w(const uint8_t* p) { uint32_t w; memcpy(&w, p, 4); return w; }
static void c907_put(uint8_t* p, uint32_t w) { memcpy(p, &w, 4); }
static uint32_t c907_ram(const uint8_t* ram, uint32_t a) { return c907_w(ram + (a & 0x1FFFFCu)); }
#define C907_IN(b, a) ((a) - (b)->start < (b)->size)
enum { C907_PMDL = 0x40, C907_PTEX, C907_CTAB, C907_LVL,   /* CHI_C907_CAR: below C907_C496 = 'not certain', a block without a mark still pairs by its size */
       C907_SPEC = 1, C907_REST, C907_C803, C907_C240, C907_SKC, C907_C227, C907_C273, C907_C683, C907_C496, C907_TXT, C907_C876, C907_SKC0, C907_C701, C907_LABEL = 0x80000000u };
/* marks that name the owner for certain; those before C496 hold only while the guest points at the block */
static int c907_sure(uint32_t id) { return id >= C907_C496; }

/* target of the code pair 'lui rt, hi' at RAM offset o: the next word that uses rt as its base; 0 = none. C222's rest table is the one
 * pair with another path in between (rest_words: lui a0 in word 15, lbu a0 in word 39). */
static uint32_t c907_pair(const uint8_t* ram, uint32_t o, uint32_t* at) {
    uint32_t l = c907_w(ram + o), rt = l >> 16 & 31u;
    if (o == 0x1BD7Cu && (c907_w(ram + 0x1BDDCu) >> 16) == 0x9084u) {
        if (at) *at = 0x1BDDCu;
        return (l << 16) + (uint32_t)(int32_t)(int16_t)c907_w(ram + 0x1BDDCu);
    }
    for (uint32_t j = 1; j < 40u && o + 4u * j < 0x200000u; j++) {
        uint32_t y = c907_w(ram + o + 4u * j), op = y >> 26, rs = y >> 21 & 31u, d = y >> 16 & 31u;
        if (rs == rt && (op == 8u || op == 9u || op == 13u || op >= 0x20u)) {
            if (at) *at = o + 4u * j;
            return (l << 16) + (op == 13u ? (y & 0xFFFFu) : (uint32_t)(int32_t)(int16_t)y);
        }
        if (op == 0u) { d = y >> 11 & 31u; if (d == rt && (y & 63u) == 0x21u && (rs == rt || (y >> 16 & 31u) == rt)) continue; }   /* addu rt, rt, x */
        else if (op < 8u || op == 0x10u || op == 0x12u || op >= 0x28u) continue;    /* branches, cop, stores write no register */
        if (d == rt) return 0u;
    }
    return 0u;
}
static int c907_car(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C907_CAR"); v = e && *e == '1'; } return v; }
#define C907_VERTS 0x8008A6BCu   /* the player's damage rows per car set: points, polygons */
#define C907_POLYS 0x8008A6FCu
/* the car pack's blocks: named by the guest words that point at them; the texture page (read at the level load only) by its size */
static uint32_t c907_car_ident(const uint8_t* ram, const C907B* b) {
    uint32_t pg = 0, md = 0;
    if (c907_ram(ram, 0x800A1AB0u) == b->start && b->size >= 4096u) return C907_PMDL;
    if (b->size == CAR_TABLES_BYTES) for (uint32_t k = 0; k < 8u; k++) if (c907_ram(ram, C907_VERTS + 4u * k) == b->start) return C907_CTAB;
    if (b->size == 1536u && c907_ram(ram, 0x8009339Cu) == b->start) return C907_LVL;
    if (b->size < 4096u || !c297_pack_on()) return 0u;
    c297_pack_caps(&pg, &md);
    return pg && b->size == ((pg + 15u) & ~15u) ? C907_PTEX : md > 16u && b->size == md ? C907_PMDL : 0u;
}
static uint32_t c907_ident(const uint8_t* ram, const C907B* b, const uint8_t* c) {
    if (b->kind) return 0u;
    if (c907_car()) { uint32_t v = c907_car_ident(ram, b); if (v) return v; }
    uint32_t w = b->size >= 4u ? c907_w(c) : 0u;
    if (w == 0x34303243u || w == 0x38323543u || w == 0x37383543u || w == 0x30393543u) return w;     /* C204 C528 C587 C590 */
    if (b->size == 32u && !memcmp(c, "You have drowned.", 18)) return C907_TXT;
    if (b->size >= 576u && c907_w(c + 0x14) == b->start + 0x40u && 0x40u + 8u * (c907_w(c + 0x3C) & 0xFFFFu) == b->size) return C907_C496;
    if (b->size >= 8u && b->size <= 192u && c[0] >= 'A' && c[0] <= 'Z') {                           /* menu labels: text and zeros only */
        uint32_t h = 0x811C9DC5u, i = 0, n = 0;
        for (; i < b->size && (!c[i] || (c[i] >= 32u && c[i] < 127u)); i++) { h = (h ^ c[i]) * 16777619u; n += c[i] != 0u; }
        if (i == b->size && n >= 5u) return C907_LABEL | h;
    }
    uint32_t a = c907_ram(ram, 0x800A1AC4u);
    if (b->size >= 16384u && a == b->start) return C907_SPEC;
    if (b->size == 368u) return C907_C803;
    if (b->size == 32u && (c907_ram(ram, 0x8001BD7Cu) >> 16) == 0x3C04u && C907_IN(b, c907_pair(ram, 0x1BD7Cu, NULL))) return C907_REST;
    if (b->size == 32u) {                                             /* C683's words: the phase, else the mission block's values of the last frame */
        uint32_t p = c907_w(c), q = c907_w(c + 12);
        if ((p >= 1u && p <= 3u) || (q && q == c907_ram(ram, 0x800976F8u) && c907_w(c + 16) == c907_ram(ram, 0x800975ECu))) return C907_C683;
    }
    if (b->size == 8192u) {                                           /* the level car's low model / the cleaned car model */
        if (c907_ram(ram, 0x800A11F8u) == b->start) return C907_C227;
        for (uint32_t k = 0; k < 13u; k++) if (c907_ram(ram, 0x800A1AB0u + 4u * k) == b->start) return C907_C273;
    }
    a = c907_ram(ram, 0x80089E90u); if (C907_IN(b, a)) return C907_C240;
    a = c907_ram(ram, 0x800937A4u); if (b->size == 128u && C907_IN(b, a)) return C907_SKC;
    if (b->size == 128u) {                                            /* RETURN TO FAULTS: surface (last word 4 or never used), borrowed slot, state bits */
        uint32_t t = c907_w(c + 56), u = c907_w(c + 76), g = c907_w(c + 96);
        if ((t == 4u || t == 0u) && u <= 64u && !(g & ~0xF3u) && (t || u || g)) return C907_C876;
    }
    return 0u;
}
/* this session's blocks: the owners know theirs, so equal-sized blocks never swap their content */
static uint32_t c907_ident_live(const uint8_t* ram, const C907B* b, const uint8_t* c) {
    if (b->kind) return 0u;
    if (c907_car()) {
        if (b->start == s_pack_mem) return C907_PMDL;
        if (b->start == s_pack_blk) return C907_PTEX;
        if (b->start == s_car_tables) return C907_CTAB;
        if (b->start == s_lvl_block) return C907_LVL;
    }
    if (b->start == s_c876_mem) return C907_C876;
    if (b->start == s_c627_skc_copy) return C907_IN(b, c907_ram(ram, 0x800937A4u)) ? C907_SKC : C907_SKC0;
    uint32_t v = chi_c907_c204_id(b->start); if (v) return v == 1u ? C907_REST : v == 2u ? C907_C683 : C907_TXT;
    v = c907_ident(ram, b, c);
    return b->start == s_c701_blk && !v ? C907_C701 : v == C907_C876 || v == C907_C683 ? 0u : v;
}
/* may the slot hold a block of its own that this session has not taken? */
static int c907_late(const C907B* b) {
    static int c904 = -1; if (c904 < 0) { const char* e = getenv("CHI_C904"); c904 = e && *e == '1'; }
    if (b->kind) return b->size == 384u;                              /* the pause map's display list */
    if (b->id & C907_LABEL) return 1;
    if (c907_car() && ((b->id >= C907_PMDL && b->id <= C907_LVL) || (b->id == 0u && (b->size == CAR_TABLES_BYTES || b->size == 1536u)))) return 1;
    switch (b->id) {
    case C907_SPEC: case C907_C240: return c904;                      /* C904 finds both again in the loaded state */
    case C907_REST: case C907_C803: case C907_C496: case C907_TXT: case C907_C683: case C907_C876: case C907_C227: case C907_C273: case 0x34303243u: case 0x30393543u: return 1;
    case C907_SKC: return 0;                                          /* the MINIS / GIANT cheat's scaled copy: its true values are not in the slot (its own message) */
    default: break;
    }
    return b->id == 0u && (b->size == 32u || b->size == 80u || b->size == 128u || b->size == 512u || b->size == 864u || b->size == 8192u
                           || b->size == 20480u || b->size == 131072u || b->size == 131328u);
}
static int c907_xd_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C907_XD"); v = e && *e == '1'; } return v; }
static int c907_city(const uint8_t* ram) {                            /* the city a RAM image stands in */
    uint32_t c = c907_ram(ram, CITY_WORD), v = c907_ram(ram, VARIANT_WORD);
    if (c != 3u || (v >> 24) != 0x56u) return (int)c;
    v &= 0xFFFFFFu; if ((v & 0xFu) == M353_VCODE) return 100 + (int)(v >> 4 & (c907_xd_on() ? 0xFu : ~0u));   /* an MP map: its set (#413: not night / start point) */
    v &= 0xFu; return v == 0u || v == 5u ? 3 : 10 + (int)(v > 5u ? v / 2u : (v + 1u) / 2u);   /* 1/2 3/4 6/7 8/9 */
}
static C907B s_c907_s[C907_MAX], s_c907_n[C907_MAX];
/* equal lists: does block s of the slot stand on a block n that another feature of this session owns? (128: a menu label, GIANT's
 * copy or RETURN TO FAULTS; 32: the drowning message or a table) An empty block fits any owner. */
static uint32_t c907_class(const C907B* b, const uint8_t* c) {
    if (b->id == C907_C876) return 3u;
    if (b->id == C907_TXT) return 4u;
    if ((b->id & C907_LABEL) || b->id == C907_C701) return 1u;
    if (b->id == C907_SKC || b->id == C907_SKC0) return 2u;
    for (uint32_t i = 0; i < b->size; i++) if (c[i]) return b->size == 128u ? 2u : 5u;
    return 0u;
}
static int c907_conflict(const C907B* s, const uint8_t* sc, const C907B* n, const uint8_t* nc) {
    if (s->kind || (s->size != 128u && s->size != 32u)) return 0;
    uint32_t a = c907_class(s, sc), b = c907_class(n, nc);
    if (s->size == 32u) return a && b && (a == 4u) != (b == 4u);
    if (s->id == C907_SKC) return n->id != C907_SKC && n->id != C907_SKC0;   /* GIANT is on in the slot */
    return a && a != b && (b || a == 3u);
}
static uint32_t c907_move(uint32_t a, const C907B* s, uint32_t ns, const C907B* n) {
    for (uint32_t i = 0; i < ns; i++) if (!s[i].kind && C907_IN(&s[i], a)) return n[s[i].to - 1u].start + (a - s[i].start);
    return a;
}
/* Which words are addresses: the program's own data up to the end of its bss (0x800D0054), the stack, scratchpad and registers
 * (from = -1, -2), any word on a 4 byte boundary; the heap (map, models, drawing lists) only the start of a block (the stand-in of a
 * model that is not loaded). Map and model bytes do hold other words of that shape (Chicago 0x80179E14, Havana 0x8016D6EC and
 * 0x8016E858, Rio 0x801859D0). In a block over 8 KB: its head, or a pointer into itself (a model's lists); the rest is data. */
#define C907_BSS_END 0xD0054u
static int c907_log(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C907_LOG"); v = e && *e == '1'; } return v; }
static uint32_t s_c907_left;
static int c907_is_ptr(int from, uint32_t o, uint32_t w, const C907B* s, uint32_t ns) {
    if (w & 3u) return 0;
    if (from == -2) return 1;
    if (from == -1) {
        if (o < C907_BSS_END || o >= 0x1FE000u) return 1;
        for (uint32_t i = 0; i < ns; i++) if (!s[i].kind && s[i].start == w) return 1;
        return 0;
    }
    return s[from].size <= 8192u || o < 0x40u || C907_IN(&s[from], w);
}
static uint32_t c907_words(uint8_t* p, uint32_t len, int from, const C907B* s, uint32_t ns, const C907B* n) {
    uint32_t hits = 0;
    for (uint32_t o = 0; o + 4u <= len; o += 4u) {
        uint32_t w = c907_w(p + o); if ((w & 0xFFE00000u) != 0x9F000000u) continue;
        uint32_t m = c907_move(w, s, ns, n); if (m == w) continue;
        int is = c907_is_ptr(from, o, w, s, ns);
        if (c907_log()) fprintf(stdout, "driver.chicago: C907W %s %d+%06X %08X %s %08X\n", from == -1 ? "ram" : from == -2 ? "cpu" : "block", from < 0 ? 0 : (int)s[from].size,
                                (unsigned)o, (unsigned)w, is ? "->" : "left, would be", (unsigned)m);
        if (is) { c907_put(p + o, m); hits++; } else s_c907_left++;
    }
    return hits;
}
/* Extra draw in a RAM image: XDD, which driver.personal holds at 1 while the option runs (every vblank, all builds since C94), else 0.
 * Driver 1's cities and the MP maps have one level for both: a slot saved without it is fine there. */
static int c907_xd(const uint8_t* ram) { return c907_ram(ram, 0x80093408u) == 1u; }
static int c907_xd_other(const uint8_t* sram, const uint8_t* live) {
    int s = c907_xd(sram), c = c907_city(sram);
    if (!c907_xd_on() || s == c907_xd(live) || (!s && (c < 10 || c >= 100))) return 0;
    fprintf(stdout, "driver.chicago: C907 slot saved with Extra draw %s, this session has it %s: not fitted\n", s ? "on" : "off", s ? "off" : "on"); fflush(stdout);
    return s ? -3 : -4;
}
static int c907_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C907"); v = e && *e == '1'; } return v; }
/* Driver 1 city, slot saved in another set's car: the row pointers of the state stand on the pack's rows. C177 keeps what it finds there as
 * 'Driver 1's own' for the next own car, so the own ones (the same for every car set) go back first; C177 then points at the pack again. */
static void c907_rows_own(void) {
    uint32_t cs = psx_mod_read_word(0x800978A0u);
    if (cs >= 8u || cs == 4u || !s_car_tables) return;
    for (uint32_t t = 0; t < 2u; t++) {
        uint32_t tab = t ? C907_POLYS : C907_VERTS, o = 0;
        if (psx_mod_read_word(tab + 4u * cs) != s_car_tables + 1200u * t) continue;
        for (uint32_t k = 0; k < 4u && !o; k++) { o = psx_mod_read_word(tab + 4u * k); if ((o >> 24) == 0x9Fu) o = 0; }
        if (o) psx_mod_write_word(tab + 4u * cs, o);
    }
}
static void c907_state_loaded(void) { c904_state_loaded(); if (c907_on() && c907_car()) c907_rows_own(); if (c907_on()) chi_c907_c204_loaded(); }
static int c907_fit(const uint8_t* rec, uint32_t rec_len, uint8_t* sram, uint8_t* spad, uint8_t* cpu, uint32_t cpu_len, uint8_t** mod, uint32_t* mod_len) {
    if (!c907_on() || rec_len < 12u || (c907_w(rec + 4) >> 31)) return 0;
    C907B *S = s_c907_s, *N = s_c907_n; uint32_t ns = c907_w(rec + 8), nn = psx_c907_dir(0, NULL, NULL, NULL), k, i, j;
    const uint8_t *cur, *live = memory_get_ram_ptr(); uint32_t used = psx_mod_memory_snapshot(&cur);
    if (ns > C907_MAX || nn > C907_MAX || rec_len < 12u + 12u * ns) return 0;
    if (!psx_c907_equal && c907_city(sram) != c907_city(live)) {
        fprintf(stdout, "driver.chicago: C907 slot of city %d, this session is in %d: not fitted\n", c907_city(sram), c907_city(live)); return -1;
    }
    if ((k = (uint32_t)c907_xd_other(sram, live)) != 0u) return (int)k;
    for (i = 0; i < ns; i++) {
        memcpy(&S[i], rec + 12u + 12u * i, 12); S[i].to = 0;
        if (!S[i].kind && (S[i].start < 0x9F000000u || S[i].start - 0x9F000000u > *mod_len || S[i].size > *mod_len - (S[i].start - 0x9F000000u))) return 0;
        S[i].id = c907_ident(sram, &S[i], S[i].kind ? NULL : *mod + (S[i].start - 0x9F000000u));
    }
    for (i = 0; i < nn; i++) { psx_c907_dir(i, &N[i].kind, &N[i].start, &N[i].size); N[i].to = 0; N[i].id = c907_ident_live(live, &N[i], N[i].kind ? NULL : cur + (N[i].start - 0x9F000000u)); }
    if (psx_c907_equal) {
        uint32_t bad = 0;
        for (i = 0; i < ns && i < nn; i++) {
            if (c907_conflict(&S[i], *mod + (S[i].start - 0x9F000000u), &N[i], cur + (N[i].start - 0x9F000000u))) {
                fprintf(stdout, "driver.chicago: C907 block %u (%08X +%u) has another owner here: slot %X, session %X\n", (unsigned)i, (unsigned)S[i].start, (unsigned)S[i].size, (unsigned)S[i].id, (unsigned)N[i].id);
                bad++;
            } else { S[i].to = i + 1u; N[i].to = i + 1u; }
        }
        if (!bad) return 2;
    }
    /* pairs: first the same mark, then the same size in the order they were taken; a certain mark never meets another one */
    for (int pass = 0; pass < 2; pass++)
        for (i = 0; i < ns; i++) for (j = 0; j < nn && !S[i].to; j++) {
            if ((psx_c907_equal && i == j) || N[j].to || S[i].kind != N[j].kind || S[i].size != N[j].size) continue;
            if (S[i].kind ? S[i].start != N[j].start : pass == 0 ? !S[i].id || S[i].id != N[j].id
                          : S[i].id != N[j].id && (S[i].id == C907_SKC || c907_sure(S[i].id) || c907_sure(N[j].id) || (S[i].id && N[j].id))) continue;
            S[i].to = j + 1u; N[j].to = i + 1u;
        }
    for (i = 0; i < ns; i++) if (!S[i].to && !c907_late(&S[i])) {
        fprintf(stdout, "driver.chicago: C907 slot block %u (%s %08X +%u, mark %X) is not known here: not fitted\n", (unsigned)i, S[i].kind ? "gdma" : "mem",
                (unsigned)S[i].start, (unsigned)S[i].size, (unsigned)S[i].id); return S[i].id == C907_SKC ? -2 : 0;
    }
    for (uint32_t o = 0; o < C907_BSS_END; o += 4u) {                 /* every code word with a block's high half must have its low half */
        uint32_t w = c907_w(sram + o);
        if ((w & 0xFFE00000u) == 0x3C000000u && (w & 0xFFFFu) >= 0x9F00u && (w & 0xFFFFu) <= 0x9F20u && !c907_pair(sram, o, NULL)) {
            fprintf(stdout, "driver.chicago: C907 code %08X: %08X has no known second half: not fitted\n", (unsigned)(0x80000000u + o), (unsigned)w); return 0;
        }
    }
    uint32_t taken = 0, moved = 0;
    for (i = 0; i < ns; i++) if (!S[i].to) {
        uint32_t a = S[i].kind ? psx_mod_alloc_gpu_dma_memory(S[i].size, 16u) : psx_mod_alloc_guest_memory(S[i].size, 16u);
        if (!a || nn >= C907_MAX || (S[i].kind && a != S[i].start)) { fprintf(stdout, "driver.chicago: C907 no place for slot block %u: not fitted\n", (unsigned)i); return 0; }
        N[nn] = S[i]; N[nn].start = a; N[nn].to = i + 1u; S[i].to = ++nn; taken++;
    }
    for (i = 0; i < ns; i++) moved += S[i].start != N[S[i].to - 1u].start;
    uint32_t len = psx_mod_memory_snapshot(&cur); uint8_t* out = (uint8_t*)malloc(len ? len : 1u); if (!out) return 0;
    memcpy(out, cur, len); if (used > len) used = len;
    uint32_t hw = 0, hc = 0;
    if (moved) {
        for (uint32_t o = 0; o < C907_BSS_END; o += 4u) {             /* code pairs first (read from the slot's own words) */
            uint32_t w = c907_w(sram + o), at = 0, a;
            if ((w & 0xFFE00000u) != 0x3C000000u || (w & 0xFFFFu) < 0x9F00u || (w & 0xFFFFu) > 0x9F20u || !(a = c907_pair(sram, o, &at))) continue;
            uint32_t m = c907_move(a, S, ns, N); if (m == a) continue;
            uint32_t y = c907_w(sram + at), ori = (y >> 26) == 13u;
            c907_put(sram + o, (w & 0xFFFF0000u) | (((ori ? m : m + 0x8000u) >> 16) & 0xFFFFu)); c907_put(sram + at, (y & 0xFFFF0000u) | (m & 0xFFFFu)); hc++;
            fprintf(stdout, "driver.chicago: C907 code %08X: %08X -> %08X\n", (unsigned)(0x80000000u + o), (unsigned)a, (unsigned)m);
        }
        s_c907_left = 0; hw = c907_words(sram, 0x200000u, -1, S, ns, N) + c907_words(spad, 1024u, -2, S, ns, N) + c907_words(cpu, cpu_len, -2, S, ns, N);
    }
    for (i = 0; i < ns; i++) if (!S[i].kind) {
        uint8_t* p = out + (N[S[i].to - 1u].start - 0x9F000000u);
        memcpy(p, *mod + (S[i].start - 0x9F000000u), S[i].size);
        if (moved) hw += c907_words(p, S[i].size, (int)i, S, ns, N);
    }
    for (k = 0; k < nn; k++) if (!N[k].to && !N[k].kind               /* this session's only: the slot has no left car / fault / rain */
                                 && (N[k].start == chi_c907_c204_blk() || N[k].start == s590_guest || N[k].start == s_c876_mem)) memset(out + (N[k].start - 0x9F000000u), 0, N[k].size);
    /* the owners that keep their data in the block and have none yet in this session */
    for (i = 0; i < ns; i++) {
        C907B* b = &N[S[i].to - 1u];
        if (S[i].kind) { if (b->size == 384u && !s_c565_ot) s_c565_ot = b->start; continue; }
        if (S[i].id == C907_PMDL) { s_pack_mem = b->start; s_pack_mem_cap = b->size; }
        else if (S[i].id == C907_PTEX) { s_pack_blk = b->start; s_pack_blk_cap = b->size; }
        else if (S[i].id == C907_CTAB || (c907_car() && !s_car_tables && S[i].id == 0u && b->size == CAR_TABLES_BYTES)) s_car_tables = b->start;
        else if (S[i].id == C907_LVL || (c907_car() && !s_lvl_block && S[i].id == 0u && b->size == 1536u && S[i].to > nn - taken)) s_lvl_block = b->start;
        else if (S[i].id == 0x30393543u && !s590_guest) s590_guest = b->start;
        else if (S[i].id == 0u && b->size == 864u && !s_c691_mask) c691_mask_set(b->start);
        else if (S[i].id == C907_C876 && !s_c876_mem) s_c876_mem = b->start;
        else chi_c907_c204(b->start, b->size, S[i].id == 0x34303243u ? 1u : S[i].id == C907_REST ? 2u : S[i].id == C907_C803 ? 3u : S[i].id == C907_TXT ? 4u : S[i].id == C907_C683 ? 5u : 0u);
    }
    chi_c907_c496();
    free(*mod); *mod = out; *mod_len = len;
    fprintf(stdout, "driver.chicago: C907 slot fitted: %u blocks, %u taken now, %u moved (%u words, %u left alone, %u code pairs), session %u blocks\n", (unsigned)ns, (unsigned)taken,
            (unsigned)moved, (unsigned)hw, (unsigned)(moved ? s_c907_left : 0u), (unsigned)hc, (unsigned)nn);
    fflush(stdout);
    return 1;
}
static void c907_paint(void) {
    static int on = -1; if (on < 0) { const char* e = getenv("CHI_C907_PAINT"); on = e && *e == '1'; }
    C869Rec r;
    uint32_t n = 0, pg = psx_mod_read_word(0x80097588u);      /* the first pair page (Restart re-reads it) */
    if (!on || s_car_sel < 0 || !s_pack || pg >= 64u || !c869_rec(s_car_sel, &r)) return;
    const uint8_t* base = pack_chunk("PGA ", &n);
    for (int v = 0; v <= r.V; v++) {                           /* 0 = as built */
        const uint8_t* e = r.rows;
        int rows = 0, ok = 1;
        for (int i = 0; ok && i < r.E; i++, e += 4u + 32u * (uint32_t)r.V) {
            if (e[0] || e[1] >= 32u) continue;
            const uint8_t* c = v ? e + 4 + 32 * (v - 1) : base && 36u + 32u * e[1] <= n ? base + 4 + 32 * e[1] : NULL;
            uint32_t q = psx_mod_read_word(0x80087030u + pg * 64u + (e[1] & ~1u) * 2u) >> (e[1] & 1u ? 16 : 0);
            rows++;
            for (int k = 0; ok && k < 16; k++) ok = c && gpu_vram_peek((int)(q & 63u) * 16 + k, (int)(q >> 6 & 511u)) == (c[2 * k] | c[2 * k + 1] << 8);
        }
        if (!rows) return;
        if (!ok) continue;
        if (s_c9_idx != s_car_sel || s_c9_v != v) { fprintf(stdout, "driver.chicago: C907 car %d keeps the loaded state's paint v %d\n", s_car_sel, v); fflush(stdout); }
        s_c9_idx = s_car_sel; s_c9_v = v;
        return;
    }
}
