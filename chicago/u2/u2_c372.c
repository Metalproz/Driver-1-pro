/* C372 (Infrastructure #115, 11.11.): Driver 2's exact paint for a D2 mission's start car (CHI_C372, runtime, default OFF until
 * its window; inside CHI_U2 + CHI_C354). #included by u2_plugin.c (uses s_u2, vram_put, gpu_vram_peek, ASSET_ROOT).
 * Driver 2 (REDRIVER2 cars.c ProcessPalletLump / DrawCarObject): civ_clut[car][texture][palette] - [0] the texture's own CLUT,
 * [p] = the PALLET lump entry with palette p - 1 (5 variants); the player car is drawn with ap.palette = playerCarColour.
 * Ours: the converter keeps 4 variants per texture (polish_cars.palettes: PALLET 0..3) in Driver 1's CLUT table 0x800BE9FC
 * (per texture 4 VRAM CLUT words = palette words 2..5, the C328 round 2 layout). C354 draws the start car with palette word
 * 1 + p (p 5 -> 5). REDRIVER2 shots (devtest/infra115/r2): M2 / M3 / M5 (Chicago, p 3) match, M11 / M20 (Havana, p 4) and M26
 * (Las Vegas, p 5) did not. Here: for each texture of car 0's model, the Driver 2 PALLET entry whose variants 0..3 are nearest
 * to our 4 kept CLUTs (C328's match) gives variant p - 1, written into the VRAM CLUT of the word car 0 is drawn with (the city's
 * day / night PALLET copy assets/u2_pallet<c><d|n>.bin, pallet_asset.py); re-asserted when Driver 1 reloads the CLUTs, put
 * back at the level start. Traffic of the same model with the same palette word shows that paint too (Driver 1 has one CLUT
 * per word; for p <= 4 = Driver 2's own variant). Host-only (M8: the same words from a guest copy of the PALLET lump). */
static int c372_on(void) { static int v = -1; if (v < 0) { const char* e = getenv("CHI_C372"); v = !(e && *e == '0'); } return v; }
typedef struct { int32_t pal, tex, tp; uint16_t c[16]; } C372Pal;
static C372Pal* s_c372; static int s_c372_n, s_c372_key = -1;
static int s_c372_k, s_c372_m = -1, s_c372_p;
static uint32_t s_c372_word[64]; static uint16_t s_c372_save[64][16], s_c372_new[64][16];
static void c372_load(int city, int night) {
    int key = city * 2 + night;
    if (key == s_c372_key) return;
    free(s_c372); s_c372 = NULL; s_c372_n = 0; s_c372_key = key;
    char b[256]; snprintf(b, sizeof b, ASSET_ROOT "u2_pallet%d%c.bin", city, night ? 'n' : 'd');
    FILE* f = fopen(b, "rb");
    if (!f) return;
    char mg[4]; int32_t n = 0;
    if (fread(mg, 1, 4, f) == 4 && !memcmp(mg, "C3PL", 4) && fread(&n, 4, 1, f) == 1 && n > 0 && n < 8192) {
        s_c372 = (C372Pal*)calloc((size_t)n, sizeof(C372Pal));
        for (int i = 0; s_c372 && i < n; i++) {
            uint8_t r[44];
            if (fread(r, 1, 44, f) != 44) break;
            memcpy(&s_c372[i].pal, r, 4); memcpy(&s_c372[i].tex, r + 4, 4); memcpy(&s_c372[i].tp, r + 8, 4);
            memcpy(s_c372[i].c, r + 12, 32);
            s_c372_n = i + 1;
        }
    }
    fclose(f);
}
static void c372_read(uint32_t w, uint16_t* c) { int x = (int)(w & 0x3Fu) * 16, y = (int)(w >> 6) & 511; for (int k = 0; k < 16; k++) c[k] = gpu_vram_peek(x + k, y); }
static int c372_dist(const uint16_t* a, const uint16_t* b) {
    int d = 0;
    for (int k = 0; k < 16; k++) for (int s = 0; s < 15; s += 5) { int x = (a[k] >> s) & 31, y = (b[k] >> s) & 31; d += (x - y) * (x - y); }
    return d;
}
static void c372_restore(void) {
    for (int i = 0; i < s_c372_k; i++) vram_put((int)(s_c372_word[i] & 0x3Fu) * 16, (int)(s_c372_word[i] >> 6) & 511, 16, 1, s_c372_save[i]);
    s_c372_k = 0; s_c372_m = -1;
}
/* resident model m drawn with Driver 2 palette p (1..5) in D2 city `city` */
static void c372_apply(int city, int night, int m, int p) {
    if (!c372_on() || p < 1 || p > 5 || m < 1 || m > 5) return;
    if (s_c372_k > 0 && s_c372_m == m && s_c372_p == p) {   /* already: re-assert where Driver 1 reloaded the CLUT */
        for (int i = 0; i < s_c372_k; i++) {
            uint16_t c[16]; c372_read(s_c372_word[i], c);
            if (memcmp(c, s_c372_new[i], 32)) vram_put((int)(s_c372_word[i] & 0x3Fu) * 16, (int)(s_c372_word[i] >> 6) & 511, 16, 1, s_c372_new[i]);
        }
        return;
    }
    if (s_c372_k > 0) c372_restore();
    c372_load(city, night);
    if (s_c372_n <= 0) return;
    int slot = p <= 4 ? p - 1 : 3;                           /* car 0's palette word 1 + p (5 -> 5) = kept slot p - 1 */
    uint32_t mp = psx_mod_read_word(0x800A1AB0u + 4u * (uint32_t)m);
    if (mp && mp < 0x00200000u) mp |= 0x80000000u;
    if (mp >> 24 != 0x80u) return;
    uint32_t polys = psx_mod_read_word(mp + 0x14u), np = psx_mod_read_half(mp + 0xEu), first = psx_mod_read_word(0x800975CCu);
    if (polys && polys < 0x00200000u) polys |= 0x80000000u;
    static const uint8_t psize[32] = { 8, 12, 16, 24, 20, 20, 28, 32, 8, 12, 16, 16, 0, 0, 0, 0, 12, 12, 12, 16, 20, 20, 24, 24, 0, 0, 0, 0, 0, 0, 0, 0 };
    uint16_t seen[128]; int ns = 0, done = 0, same = 0, miss = 0;
    uint32_t q = polys;
    for (uint32_t i = 0; i < np && ns < 128; i++) {
        uint32_t t = psx_mod_read_byte(q) & 31u;
        if (t >= 20u && t <= 23u) {
            uint16_t pt = (uint16_t)(psx_mod_read_byte(q + 1u) | (psx_mod_read_byte(q + 2u) << 8));
            int dup = 0; for (int j = 0; j < ns; j++) dup |= seen[j] == pt;
            if (!dup) seen[ns++] = pt;
        }
        q += psize[t] ? psize[t] : 4u;
    }
    s_c372_m = m; s_c372_p = p;
    for (int j = 0; j < ns && s_c372_k < 64; j++) {
        uint32_t page = seen[j] & 0xFFu, tex = seen[j] >> 8;
        if (page < first || page > first + 1u || tex >= 30u) continue;
        uint32_t base = 0x800BE9FCu + 600u * (page - first) + 20u * tex, w[4]; uint16_t v[4][16];
        for (int s = 0; s < 4; s++) { w[s] = psx_mod_read_word(base + 4u * (uint32_t)s) & 0xFFFFu; c372_read(w[s], v[s]); }
        if (!w[slot]) continue;
        int dup = 0; for (int i = 0; i < s_c372_k; i++) dup |= s_c372_word[i] == w[slot];
        if (dup) continue;
        int best = -1, bd = 1 << 30;                          /* the Driver 2 texture whose variants 0..3 are nearest */
        for (int i = 0; i < s_c372_n; i++) {
            if (s_c372[i].pal != 0) continue;
            int d = 0;
            for (int s = 0; s < 4; s++) {
                int f = -1;
                for (int k = 0; k < s_c372_n; k++) if (s_c372[k].pal == s && s_c372[k].tp == s_c372[i].tp && s_c372[k].tex == s_c372[i].tex) { f = k; break; }
                d += f < 0 ? 1 << 20 : c372_dist(s_c372[f].c, v[s]);
            }
            if (d < bd) { bd = d; best = i; }
        }
        int vk = -1;
        for (int k = 0; best >= 0 && k < s_c372_n; k++) if (s_c372[k].pal == p - 1 && s_c372[k].tp == s_c372[best].tp && s_c372[k].tex == s_c372[best].tex) vk = k;
        if (vk < 0 || bd > 16 * 4 * 3) { miss++; continue; }
        if (!memcmp(s_c372[vk].c, v[slot], 32)) { same++; continue; }
        s_c372_word[s_c372_k] = w[slot];
        memcpy(s_c372_save[s_c372_k], v[slot], 32);
        memcpy(s_c372_new[s_c372_k], s_c372[vk].c, 32);
        vram_put((int)(w[slot] & 0x3Fu) * 16, (int)(w[slot] >> 6) & 511, 16, 1, s_c372[vk].c);
        s_c372_k++; done++;
    }
    if (u2_log()) fprintf(stdout, "driver.chicago: U2 C372 start car model %d Driver 2 palette %d: %d textures, %d recoloured, %d already Driver 2's, %d not found\n",
                          m, p, ns, done, same, miss);
}
