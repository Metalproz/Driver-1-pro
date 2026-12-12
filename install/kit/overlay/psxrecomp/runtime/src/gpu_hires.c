/* gpu_hires.c - C334 (driver_personal, Infrastructure #106): host-only full-size texture replacement.
 * See gpu_hires.h. Table format (<lev>.hrt.bin, written by driver_personal/chicago/texrepack.py c334_blob):
 *   "HRT1", u32 n, n x { u16 x, y, w, h (page-local 4-bit texels), u64 FNV-1a over the w*h shrunk texel values,
 *   u16 ow, oh, u32 offset }, then the data block (ow*oh original texel values, one byte each).
 * Texture pages are 256 x 256 4-bit texels at 64-halfword / 256-row alignment, so a page-local position is the
 * same in every slot: entries are matched in every 256 x 256 block of the covered region. */
#include "gpu_hires.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { uint16_t x, y, w, h; uint64_t hash; uint16_t ow, oh; const uint8_t *data; } HrEnt;
typedef struct { uint16_t x, y, w, h; int first, n; } HrGrp;

static volatile int s_enabled;
static volatile int s_ready;                 /* tables loaded and indexed */
static HrEnt  *s_ent;  static int s_nent, s_cap_ent;
static HrGrp  *s_grp;  static int s_ngrp;
static uint8_t **s_files; static int s_nfiles;
static uint16_t s_shadow[GPU_HIRES_H * (GPU_HIRES_W4 / 4)];   /* VRAM halfwords x 512..1023, y 0..511 */
static uint8_t *s_out;  static size_t s_out_cap;
static unsigned s_n_upload, s_n_eval, s_n_match, s_n_dirty;
static unsigned long long s_put_bytes; static unsigned s_n_put;   /* C645 (#210): index bytes handed to put() */
static int16_t *s_mcache;                   /* [16 blocks][s_ngrp]: -2 unknown, -1 no match, else entry index in the group */
static int s_mcache_n;

void gpu_hires_enable(void) { s_enabled = 1; }
int  gpu_hires_on(void) { return s_enabled && s_ready; }
int  gpu_hires_enabled(void) { return s_enabled; }   /* C831 (#347): Mods 'Max Quality (PC only)' active (tables or not) */

static int ent_cmp(const void *a, const void *b) {
    const HrEnt *p = a, *q = b;
    if (p->y != q->y) return p->y < q->y ? -1 : 1;
    if (p->x != q->x) return p->x < q->x ? -1 : 1;
    if (p->w != q->w) return p->w < q->w ? -1 : 1;
    if (p->h != q->h) return p->h < q->h ? -1 : 1;
    return p->hash < q->hash ? -1 : p->hash > q->hash ? 1 : 0;
}

static void build_index(void) {
    qsort(s_ent, (size_t)s_nent, sizeof *s_ent, ent_cmp);
    free(s_grp); s_grp = NULL; s_ngrp = 0;
    if (!s_nent) return;
    s_grp = (HrGrp *)malloc(sizeof *s_grp * (size_t)s_nent);
    for (int i = 0; i < s_nent; i++) {
        HrEnt *e = &s_ent[i];
        HrGrp *g = s_ngrp ? &s_grp[s_ngrp - 1] : NULL;
        if (g && g->x == e->x && g->y == e->y && g->w == e->w && g->h == e->h) { g->n++; continue; }
        g = &s_grp[s_ngrp++];
        g->x = e->x; g->y = e->y; g->w = e->w; g->h = e->h; g->first = i; g->n = 1;
    }
    free(s_mcache); s_mcache = NULL; s_mcache_n = 0;          /* C645: new tables -> every cached match unknown */
}

int gpu_hires_load(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *b = (n > 8) ? (uint8_t *)malloc((size_t)n) : NULL;
    if (!b || fread(b, 1, (size_t)n, f) != (size_t)n || memcmp(b, "HRT1", 4)) { fclose(f); free(b); return 0; }
    fclose(f);
    uint32_t cnt; memcpy(&cnt, b + 4, 4);
    size_t head = 8 + (size_t)cnt * 24;
    if (head > (size_t)n) { free(b); return 0; }
    const uint8_t *data = b + head; size_t dlen = (size_t)n - head;
    int added = 0;
    s_ready = 0;
    for (uint32_t i = 0; i < cnt; i++) {
        const uint8_t *r = b + 8 + (size_t)i * 24;
        HrEnt e; uint32_t off;
        memcpy(&e.x, r, 2); memcpy(&e.y, r + 2, 2); memcpy(&e.w, r + 4, 2); memcpy(&e.h, r + 6, 2);
        memcpy(&e.hash, r + 8, 8); memcpy(&e.ow, r + 16, 2); memcpy(&e.oh, r + 18, 2); memcpy(&off, r + 20, 4);
        if (!e.w || !e.h || !e.ow || !e.oh || e.x + e.w > 256 || e.y + e.h > 256 ||
            (size_t)off + (size_t)e.ow * e.oh > dlen) continue;
        e.data = data + off;
        if (s_nent == s_cap_ent) {
            s_cap_ent = s_cap_ent ? s_cap_ent * 2 : 4096;
            s_ent = (HrEnt *)realloc(s_ent, sizeof *s_ent * (size_t)s_cap_ent);
        }
        s_ent[s_nent++] = e; added++;
    }
    s_files = (uint8_t **)realloc(s_files, sizeof *s_files * (size_t)(s_nfiles + 1));
    s_files[s_nfiles++] = b;
    build_index();
    s_ready = s_nent > 0;
    return added;
}

static inline int nib(int x4, int y) {      /* region texel (x4 0..2047, y 0..511) from the shadow */
    uint16_t hw = s_shadow[y * (GPU_HIRES_W4 / 4) + (x4 >> 2)];
    return (hw >> ((x4 & 3) * 4)) & 15;
}
static uint64_t hash_at(int x4, int y, int w, int h) {
    uint64_t hv = 0xCBF29CE484222325ull;
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++)
            hv = (hv ^ (uint64_t)nib(x4 + i, y + j)) * 0x100000001B3ull;
    return hv;
}

/* C645 (driver_personal #210) test aid, PSX_HIRES_VERIFY=1 only: s_mirror = every index the module handed to put() (the
 * index image as it should be on the GPU); gpu_hires_verify re-evaluates every block from the shadow and counts the
 * index texels that differ from the mirror (= a stale / wrong replacement on screen). */
static uint8_t *s_mirror;
/* C645 (driver_personal #210, user probe 58 snaps 190321 / 191441: after the pause map the player car's texture garbage, the
 * minimap pink, the far background blocky, map screen EMU 53 %): every CPU upload into a texture page (the pause map streams
 * ALL its 32 x 32 tiles through one minimap-ring slot, ~500 a second while panning) re-hashed every table texture around it and
 * re-sent the whole grown rect of the index image (measured Rio: 1650 puts / 620 MB per 120 presents while panning), each
 * through a staging buffer + one-shot copy + batch flush; a put the renderer could not stage was silently lost and left
 * stale replacement texels on screen. PSX_C645_HIRES=1 (runtime, default OFF = the old path): (a) per block a cache of each
 * table group's match (invalidated only for groups the change touches: same result as re-hashing, the shadow changes only
 * through these entry points); (b) s_mirror = the index image as the renderer holds it; only the texel rect that really
 * differs is sent (nothing when the replacement did not change: the map's tiles never match a city texture); (c) a put the
 * renderer reports lost (gpu_hires_put_lost) marks its rect unknown (254) and the next upload re-sends every block's
 * differences (self-healing). PC only like C334. */
static int c645_on(void) { static int on = -1; if (on < 0) { const char *e = getenv("PSX_C645_HIRES"); on = e && *e == '1'; } return on; }
static volatile int s_put_lost; static int s_heal;
static unsigned s_n_lost, s_n_skip;
void gpu_hires_put_lost(void) { s_put_lost = 1; s_n_lost++; }
static uint8_t *mirror_get(void) {
    const size_t n = (size_t)GPU_HIRES_W4 * GPU_HIRES_S * GPU_HIRES_H * GPU_HIRES_S;
    if (!s_mirror) { s_mirror = (uint8_t *)malloc(n); if (s_mirror) memset(s_mirror, 255, n); }
    return s_mirror;
}
static void mirror_fill(int x4, int y, int w4, int h, uint8_t v) {
    const int S = GPU_HIRES_S, W = GPU_HIRES_W4 * GPU_HIRES_S;
    if (!mirror_get()) return;
    for (int j = 0; j < h * S; j++) memset(s_mirror + (size_t)(y * S + j) * W + (size_t)x4 * S, v, (size_t)w4 * S);
}
static int verify_on(void) { static int on = -1; if (on < 0) { const char *e = getenv("PSX_HIRES_VERIFY"); on = e && *e == '1'; } return on; }
static void mirror_store(int x4, int y, int w4, int h, const uint8_t *idx) {
    const int S = GPU_HIRES_S, W = GPU_HIRES_W4 * GPU_HIRES_S;
    if (!mirror_get()) return;
    for (int j = 0; j < h * S; j++) memcpy(s_mirror + (size_t)(y * S + j) * W + (size_t)x4 * S, idx + (size_t)j * w4 * S, (size_t)w4 * S);
}
static unsigned s_cmp_bad; static int s_cmp_fx = -1, s_cmp_fy = -1;
static void mirror_cmp(int x4, int y, int w4, int h, const uint8_t *idx) {
    const int S = GPU_HIRES_S, W = GPU_HIRES_W4 * GPU_HIRES_S;
    if (!s_mirror) return;
    for (int j = 0; j < h * S; j++) {
        const uint8_t *m = s_mirror + (size_t)(y * S + j) * W + (size_t)x4 * S, *e = idx + (size_t)j * w4 * S;
        for (int i = 0; i < w4 * S; i++)
            if (m[i] != e[i]) { if (!s_cmp_bad) { s_cmp_fx = x4 + i / S; s_cmp_fy = y + j / S; } s_cmp_bad++; }
    }
}

/* Re-evaluate block (bx, by) for the changed block-local rect [rx0, rx1) x [ry0, ry1) and emit it. */
static uint8_t *s_vout; static size_t s_vout_cap;     /* C645 verify's own buffer */
static void eval_block_v(int bx, int by, int rx0, int ry0, int rx1, int ry1, gpu_hires_put_fn put, int vfy) {
    uint8_t **pout = vfy ? &s_vout : &s_out; size_t *pcap = vfy ? &s_vout_cap : &s_out_cap;
    int16_t *cache = NULL;
    if (c645_on() && !vfy && s_ngrp > 0) {                      /* C645: this block's match cache */
        if (!s_mcache || s_mcache_n != s_ngrp) {
            free(s_mcache); s_mcache = (int16_t *)malloc(sizeof *s_mcache * 16u * (size_t)s_ngrp); s_mcache_n = s_ngrp;
            if (s_mcache) for (size_t i = 0; i < 16u * (size_t)s_ngrp; i++) s_mcache[i] = -2;
        }
        if (s_mcache) cache = s_mcache + (size_t)(by * 8 + bx) * (size_t)s_ngrp;
    }
    const int S = GPU_HIRES_S;
    int ex0 = rx0, ey0 = ry0, ex1 = rx1, ey1 = ry1;
    for (int k = 0; k < s_ngrp; k++) {       /* grow the emitted rect over every texture the change touches */
        const HrGrp *g = &s_grp[k];
        if (g->x < rx1 && g->x + g->w > rx0 && g->y < ry1 && g->y + g->h > ry0) {
            if (g->x < ex0) ex0 = g->x;
            if (g->y < ey0) ey0 = g->y;
            if (g->x + g->w > ex1) ex1 = g->x + g->w;
            if (g->y + g->h > ey1) ey1 = g->y + g->h;
        }
    }
    int ew = ex1 - ex0, eh = ey1 - ey0;
    if (ew <= 0 || eh <= 0) return;
    size_t need = (size_t)ew * S * (size_t)eh * S;
    if (need > *pcap) { free(*pout); *pout = (uint8_t *)malloc(need); *pcap = *pout ? need : 0; if (!*pout) return; }
    uint8_t *out = *pout;
    memset(out, 255, need);
    int ox4 = bx * 256, oy = by * 256;
    for (int k = 0; k < s_ngrp; k++) {
        const HrGrp *g = &s_grp[k];
        if (!(g->x < ex1 && g->x + g->w > ex0 && g->y < ey1 && g->y + g->h > ey0)) continue;
        const HrEnt *m = NULL;
        int16_t *mc = (cache && !vfy) ? &cache[k] : NULL;
        int touched = g->x < rx1 && g->x + g->w > rx0 && g->y < ry1 && g->y + g->h > ry0;
        if (mc && !touched && *mc != -2) {                       /* C645: texels unchanged since the last hash */
            s_n_skip++;
            if (*mc >= 0) m = &s_ent[g->first + *mc];
        } else {
            s_n_eval++;
            uint64_t hv = hash_at(ox4 + g->x, oy + g->y, g->w, g->h);
            for (int i = 0; i < g->n; i++)
                if (s_ent[g->first + i].hash == hv) { m = &s_ent[g->first + i]; break; }
            if (mc) *mc = m ? (int16_t)(m - &s_ent[g->first]) : -1;
        }
        if (!m) continue;
        s_n_match++;
        int cx0 = g->x > ex0 ? g->x : ex0, cx1 = g->x + g->w < ex1 ? g->x + g->w : ex1;
        int cy0 = g->y > ey0 ? g->y : ey0, cy1 = g->y + g->h < ey1 ? g->y + g->h : ey1;
        int tw = g->w * S, th = g->h * S;
        for (int ty = (cy0 - g->y) * S; ty < (cy1 - g->y) * S; ty++) {
            const uint8_t *srow = m->data + (size_t)((ty * m->oh) / th) * m->ow;
            uint8_t *drow = out + (size_t)((g->y - ey0) * S + ty) * ((size_t)ew * S) + (size_t)(g->x - ex0) * S;
            for (int tx = (cx0 - g->x) * S; tx < (cx1 - g->x) * S; tx++)
                drow[tx] = srow[(tx * m->ow) / tw] & 15;
        }
    }
    if (!vfy && c645_on() && mirror_get()) {                    /* C645: send only the texels whose index changed */
        const int W = GPU_HIRES_W4 * S;
        int dx0 = ew * S, dx1 = -1, dy0 = eh * S, dy1 = -1;
        for (int j = 0; j < eh * S; j++) {
            const uint8_t *a = out + (size_t)j * ew * S, *b = s_mirror + (size_t)((oy + ey0) * S + j) * W + (size_t)(ox4 + ex0) * S;
            if (!memcmp(a, b, (size_t)ew * S)) continue;
            int i0 = 0, i1 = ew * S - 1;
            while (a[i0] == b[i0]) i0++;
            while (a[i1] == b[i1]) i1--;
            if (i0 < dx0) dx0 = i0;
            if (i1 > dx1) dx1 = i1;
            if (j < dy0) dy0 = j;
            dy1 = j;
        }
        if (dx1 < 0) return;                                     /* the replacement did not change: nothing to send */
        int tx0 = dx0 / S, tx1 = dx1 / S + 1, ty0 = dy0 / S, ty1 = dy1 / S + 1, tw = tx1 - tx0, th = ty1 - ty0;
        static uint8_t *s_dout; static size_t s_dout_cap;
        size_t dn = (size_t)tw * S * (size_t)th * S;
        if (dn > s_dout_cap) { free(s_dout); s_dout = (uint8_t *)malloc(dn); s_dout_cap = s_dout ? dn : 0; if (!s_dout) return; }
        for (int j = 0; j < th * S; j++)
            memcpy(s_dout + (size_t)j * tw * S, out + (size_t)(ty0 * S + j) * ew * S + (size_t)tx0 * S, (size_t)tw * S);
        s_n_put++; s_put_bytes += dn; s_put_lost = 0;
        put(ox4 + ex0 + tx0, oy + ey0 + ty0, tw, th, s_dout);
        if (s_put_lost) { mirror_fill(ox4 + ex0 + tx0, oy + ey0 + ty0, tw, th, 254); s_heal = 1; }
        else for (int j = 0; j < th * S; j++)
            memcpy(s_mirror + (size_t)((oy + ey0 + ty0) * S + j) * W + (size_t)(ox4 + ex0 + tx0) * S, s_dout + (size_t)j * tw * S, (size_t)tw * S);
        return;
    }
    if (verify_on() && !vfy) mirror_store(ox4 + ex0, oy + ey0, ew, eh, out);   /* C645 test aid */
    if (!vfy) { s_n_put++; s_put_bytes += need; }
    s_put_lost = 0;
    put(ox4 + ex0, oy + ey0, ew, eh, out);
    if (!vfy && s_put_lost && s_mirror) mirror_fill(ox4 + ex0, oy + ey0, ew, eh, 254);   /* (verify: the GPU lacks this put) */
    static int log = -1;
    if (log < 0) { const char *e = getenv("PSX_HIRES_LOG"); log = e && *e == '1'; }
    if (log) fprintf(stdout, "gpu_hires: block %d,%d rect %d,%d %dx%d -> evals %u matches %u\n",
                     bx, by, ex0, ey0, ew, eh, s_n_eval, s_n_match);
}

static void eval_block(int bx, int by, int rx0, int ry0, int rx1, int ry1, gpu_hires_put_fn put) {
    eval_block_v(bx, by, rx0, ry0, rx1, ry1, put, 0);
}

static void eval_rect(int x4a, int ya, int x4b, int yb, gpu_hires_put_fn put) {   /* region texels, end exclusive */
    for (int by = ya >> 8; by <= (yb - 1) >> 8 && by < 2; by++)
        for (int bx = x4a >> 8; bx <= (x4b - 1) >> 8 && bx < 8; bx++) {
            int rx0 = x4a - bx * 256, rx1 = x4b - bx * 256, ry0 = ya - by * 256, ry1 = yb - by * 256;
            if (rx0 < 0) rx0 = 0;
            if (ry0 < 0) ry0 = 0;
            if (rx1 > 256) rx1 = 256;
            if (ry1 > 256) ry1 = 256;
            if (rx0 < rx1 && ry0 < ry1) eval_block(bx, by, rx0, ry0, rx1, ry1, put);
        }
}

/* Clip a VRAM rect to the covered region; returns 0 if outside. */
static int clip(int *x, int *y, int *w, int *h, int *sx, int *sy) {
    *sx = *sy = 0;
    if (*x < GPU_HIRES_X0) { *sx = GPU_HIRES_X0 - *x; *w -= *sx; *x = GPU_HIRES_X0; }
    if (*y < 0) { *sy = -*y; *h += *y; *y = 0; }
    if (*x + *w > 1024) *w = 1024 - *x;
    if (*y + *h > GPU_HIRES_H) *h = GPU_HIRES_H - *y;
    return *w > 0 && *h > 0;
}

static void c645_heal(gpu_hires_put_fn put) {               /* C645: a put was lost -> re-send every block's differences */
    static unsigned cool;
    if (!s_heal || !c645_on()) return;
    if (cool) { cool--; return; }                               /* (lost again last time: retry after 64 more calls) */
    s_heal = 0;
    for (int by = 0; by < 2; by++) for (int bx = 0; bx < 8; bx++) eval_block_v(bx, by, 0, 0, 256, 256, put, 0);
    static int lg;
    if (s_heal) cool = 64;
    if (lg++ < 8) fprintf(stdout, "gpu_hires: C645 heal after a lost put (lost %u)%s\n", s_n_lost, s_heal ? ": lost again" : "");
}

void gpu_hires_upload(int x, int y, int w, int h, const uint16_t *data, gpu_hires_put_fn put) {
    if (!gpu_hires_on() || !put || !data) return;
    c645_heal(put);
    int pitch = w, sx, sy;
    if (!clip(&x, &y, &w, &h, &sx, &sy)) return;
    s_n_upload++;
    for (int j = 0; j < h; j++)
        memcpy(&s_shadow[(y + j) * (GPU_HIRES_W4 / 4) + (x - GPU_HIRES_X0)], data + (size_t)(sy + j) * pitch + sx,
               (size_t)w * 2);
    eval_rect((x - GPU_HIRES_X0) * 4, y, (x - GPU_HIRES_X0 + w) * 4, y + h, put);
}

void gpu_hires_dirty(int x, int y, int w, int h, const uint16_t *src, int src_pitch, gpu_hires_put_fn put) {
    if (!gpu_hires_on() || !put) return;
    c645_heal(put);
    int sx, sy;
    if (!clip(&x, &y, &w, &h, &sx, &sy)) return;
    s_n_dirty++;
    for (int j = 0; j < h; j++) {
        uint16_t *d = &s_shadow[(y + j) * (GPU_HIRES_W4 / 4) + (x - GPU_HIRES_X0)];
        if (src) memcpy(d, src + (size_t)(sy + j) * src_pitch + sx, (size_t)w * 2);
        else memset(d, 0, (size_t)w * 2);      /* unknown content: never matches a texture (texel 0 rows hash apart) */
    }
    eval_rect((x - GPU_HIRES_X0) * 4, y, (x - GPU_HIRES_X0 + w) * 4, y + h, put);
}

void gpu_hires_stats(char *out, int cap) {
    snprintf(out, (size_t)cap, "hires on=%d entries=%d groups=%d files=%d uploads=%u evals=%u matches=%u dirty=%u",
             gpu_hires_on(), s_nent, s_ngrp, s_nfiles, s_n_upload, s_n_eval, s_n_match, s_n_dirty);
}

void gpu_hires_verify(const uint16_t *vram) {
    static int on = -1; static unsigned n, checks, bad_total;
    if (on < 0) { const char *e = getenv("PSX_HIRES_VERIFY"); on = e && *e == '1'; }
    if (!on || !vram || !gpu_hires_on() || (++n % 120)) return;
    unsigned bad = 0; int fx = -1, fy = -1;
    for (int y = 0; y < GPU_HIRES_H; y++)
        for (int x = 0; x < GPU_HIRES_W4 / 4; x++)
            if (s_shadow[y * (GPU_HIRES_W4 / 4) + x] != vram[y * 1024 + GPU_HIRES_X0 + x]) { if (!bad) { fx = x + GPU_HIRES_X0; fy = y; } bad++; }
    checks++; bad_total += bad != 0;
    fprintf(stdout, "gpu_hires: verify %u: %u halfwords differ (first %d,%d); checks with a difference %u; matches %u\n",
            checks, bad, fx, fy, bad_total, s_n_match);
    if (s_mirror) {                       /* C645 (#210): the index image handed to put() vs a fresh evaluation of every block */
        static unsigned idx_bad_total; static unsigned long long pb0; static unsigned np0;
        unsigned ne = s_n_eval, nm = s_n_match;
        s_cmp_bad = 0; s_cmp_fx = s_cmp_fy = -1;
        for (int by = 0; by < 2; by++) for (int bx = 0; bx < 8; bx++) eval_block_v(bx, by, 0, 0, 256, 256, mirror_cmp, 1);
        s_n_eval = ne; s_n_match = nm;
        idx_bad_total += s_cmp_bad != 0;
        fprintf(stdout, "gpu_hires: verify %u: index image %u texels stale (first VRAM %d,%d); checks with stale texels %u; uploads %u dirty %u; puts +%u (+%llu KB)\n",
                checks, s_cmp_bad, s_cmp_fx >= 0 ? GPU_HIRES_X0 + s_cmp_fx / 4 : -1, s_cmp_fy, idx_bad_total, s_n_upload, s_n_dirty,
                s_n_put - np0, (s_put_bytes - pb0) >> 10);
        np0 = s_n_put; pb0 = s_put_bytes;
    }
}
