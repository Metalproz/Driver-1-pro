/* C268 U2 (Infrastructure #79): the stream-car sim's world (u2_carsim.h U2SimWorld callbacks), shared by the offline
 * harness (u2_simtest.c) and the plugin (u2_plugin.c) so both run the same code:
 *   surface = dr2roads.c sdGetCell / sdHeightOnPlane / FindSurfaceD2 over the d2sf asset (d2surf_asset.py layout, the
 *             plugin's C37 surface asset),
 *   boxes   = objcoll.c CheckScenaryCollisions' candidate list over the u2_world asset (devtools/u2/simdata.py: the D2
 *             LEV's cell objects as our converted level keeps them + their COLLISION_PACKETs), in cell-list order,
 *   smash   = damage_object's OBJECT_SMASHED_MARK, kept as a short id list owned by the caller (the plugin keeps it in
 *             guest memory with the sim state: rewind / replays restore it).
 * Host code (static, malloc for the object grid); the PS1 path (M8) = Driver 2's own sdGetCell over the loaded regions +
 * the cell list, as Driver 2. Header-only: #include it once per program. */
#ifndef U2_SIMWORLD_H
#define U2_SIMWORLD_H
#include "u2_carsim.h"
#include <stdlib.h>
#include <string.h>

typedef struct { int32_t flags2, shape, sphere, n; const int16_t* box; } U2WMdl;
typedef struct { int32_t x, y, z, yang, model; } U2WObj;
#define U2W_GRIDN 512
typedef struct {
    /* d2sf surface */
    const uint8_t* sf; long sfn;
    int32_t across, halfx, halfz, ncurve;
    const uint8_t* reg[4096]; int32_t reglen[4096];
    const int32_t* curves;
    /* boxes */
    U2WMdl mdl[2048]; U2WObj* obj; int nobj; int* cellhead; int* next; int32_t maxsph;
    /* libgte tables */
    const int16_t* rcossin; const int16_t* ratan;
    /* smashed objects (caller-owned list) */
    int32_t* smash_ids; int32_t* smash_n; int32_t smash_max; int32_t smash_ring;   /* C446: 1 = the newest smash_max objects are kept (ring) */
    /* event surfaces (dr2roads.c sdGetCell -> event.c EventSurface): Chicago's lifting bridges, surface 16 + leaf;
     * ev_rot = the 16 leaves' rotation this frame (caller: the plugin's C235 state / the harness), NULL = all down */
    int32_t bridges; const int32_t* ev_rot;
} U2WCtx;

/* event.c LiftingBridges (Chicago): pivot p0, meeting point p1, pivot p2, axis (1 = leaves along x: flags 0x21, dist = x) */
static const int32_t u2w_bridge_tab[8][4] = {
    { -182784, -175616, -168448, 1 }, { -312832, -305664, -298496, 1 }, { -311808, -304640, -297472, 1 },
    { -256512, -249344, -242176, 1 }, { -262656, -255488, -248320, 1 }, { 170496, 177664, 184832, 0 },
    { -12800, -5632, 1536, 0 },       { -6656, 512, 7680, 0 } };
/* event.c GetBridgeRotation + SetUpEvents' timer offsets (Random2(0) at the level setup = 0x6EF3, C235): the 16 leaves'
 * rotations at game frame fc (timer = (offset + fc) % 8000, odd leaves negative) - the harness's bridges */
static void u2w_bridge_rots(const U2WCtx* c, int32_t fc, int32_t out[16]) {
    for (int n = 0; n < 8; n++) {
        int32_t off = ((0x6EF3 >> (n & 31)) & 255) * 32 % 8000, t = (int32_t)((((int64_t)off + fc) % 8000 + 8000) % 8000), r = 0;
        if (t <= 2600) { if (t > 1600) t = 2600 - t; else if (t > 1000) t = 1000; r = (4096 - (int32_t)c->rcossin[(((t * 2048) / 1000) & 4095) * 2 + 1]) * 800 / 8192; }
        out[2 * n] = r; out[2 * n + 1] = -r;
    }
}

static int32_t u2w_le32(const uint8_t* p) { return (int32_t)((uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24); }
static int32_t u2w_le16(const uint8_t* p) { return (int16_t)((uint16_t)p[0] | (uint16_t)p[1] << 8); }
static int32_t u2w_sbits(uint32_t v, int lo, int n) { int32_t x = (int32_t)((v >> lo) & ((1u << n) - 1u)); return (x & (1 << (n - 1))) ? x - (1 << n) : x; }
#define U2W_SIN(c, a) ((int32_t)(c)->rcossin[((a) & 4095) * 2])
#define U2W_COS(c, a) ((int32_t)(c)->rcossin[((a) & 4095) * 2 + 1])

static int32_t u2w_ratan2(const U2WCtx* c, int32_t y, int32_t x) {     /* libgte ratan2 */
    int xs = 0, ys = 0; int32_t r;
    if (x < 0) { xs = 1; x = -x; }
    if (y < 0) { ys = 1; y = -y; }
    if (x == 0 && y == 0) return 0;
    if (y < x) { r = (y & 0x7FE00000) ? y / (x >> 10) : (y << 10) / x; r = c->ratan[r]; }
    else { r = (x & 0x7FE00000) ? x / (y >> 10) : (x << 10) / y; r = 1024 - c->ratan[r]; }
    if (xs) r = 2048 - r;
    if (ys) r = -r;
    return r;
}

/* the d2sf asset: "D2SF", ver, across, halfx, halfz, scale, offx, offz, nreg, ncurve, nreg x (idx, off, len), curves */
static int u2w_surface_init(U2WCtx* c, const uint8_t* sf, long n) {
    if (!sf || n < 40 || memcmp(sf, "D2SF", 4) != 0) return 0;
    c->sf = sf; c->sfn = n;
    c->across = u2w_le32(sf + 8); c->halfx = u2w_le32(sf + 12); c->halfz = u2w_le32(sf + 16);
    int32_t nreg = u2w_le32(sf + 32); c->ncurve = u2w_le32(sf + 36);
    memset(c->reg, 0, sizeof c->reg); memset(c->reglen, 0, sizeof c->reglen);
    for (int i = 0; i < nreg; i++) {
        int32_t idx = u2w_le32(sf + 40 + 12 * i), off = u2w_le32(sf + 44 + 12 * i), sz = u2w_le32(sf + 48 + 12 * i);
        if (idx >= 0 && idx < 4096 && off > 0 && off + sz <= n) { c->reg[idx] = sf + off; c->reglen[idx] = sz; }
    }
    c->curves = (const int32_t*)(sf + 40 + 12 * nreg);
    return 1;
}
/* dr2roads.c sdGetCell (= driver_chicago.c d2sf_cell) */
static const uint8_t* u2w_cell(const U2WCtx* c, int32_t x, int32_t z, int32_t vy) {
    int32_t cx = x - 512, cz = z - 512;
    int32_t rx = (cx + c->halfx) >> 16, rz = (cz + c->halfz) >> 16;
    if (rx < 0 || rz < 0 || rx >= c->across) return NULL;
    int32_t ridx = rz * c->across + rx;
    if (ridx < 0 || ridx >= 4096 || !c->reg[ridx]) return NULL;
    const uint8_t* buf = c->reg[ridx]; int32_t len = c->reglen[ridx];
    if (u2w_le16(buf) != 2) return NULL;
    uint32_t po = (uint16_t)u2w_le16(buf + 2), lo = (uint16_t)u2w_le16(buf + 4), no = (uint16_t)u2w_le16(buf + 6);
    int32_t lx = cx & 1023, ly = cz & 1023;
    uint32_t so = 8u + 2u * (uint32_t)(((cx >> 10) & 63) + ((cz >> 10) & 63) * 64);
    if (so + 2 > (uint32_t)len) return NULL;
    int32_t s = u2w_le16(buf + so);
    if (s == -1) return NULL;
    uint32_t sp = 0; int inlist = 0;
    if ((s & 0x6000) == 0x2000) {
        sp = lo + 2u * (uint32_t)(s & 0x1FFF);
        for (int k = 0; k < 16; k++) {
            if (sp + 4 > (uint32_t)len) return NULL;
            int32_t thr = u2w_le16(buf + sp);
            if (-256 - vy > thr) { sp += 4; if (u2w_le16(buf + sp) == -0x8000) break; } else break;
        }
        sp += 2; inlist = 1; s = u2w_le16(buf + sp);
    }
    for (int guard = 0; guard < 8 && (s & 0x4000); guard++) {
        uint32_t np = no + 4u * (uint32_t)(s & 0x3FFF);
        for (int k = 0; k < 64; k++) {
            if (np + 4 > (uint32_t)len) return NULL;
            uint32_t v = (uint32_t)u2w_le32(buf + np);
            if ((int32_t)v >= 0) break;
            int32_t angle = u2w_sbits(v, 0, 11), dist = u2w_sbits(v, 11, 12), off = u2w_sbits(v, 23, 8);
            int32_t dot = ly * U2W_COS(c, angle) - lx * U2W_SIN(c, angle);
            np += (dot < dist * 4096) ? 4u : 4u * (uint32_t)off;
        }
        int32_t r = u2w_le16(buf + np);
        if (r == 0x7FFF) { if (!inlist) return NULL; sp += 4; if (sp + 2 > (uint32_t)len) return NULL; s = u2w_le16(buf + sp); continue; }
        s = r;
    }
    if (s < 0) return NULL;
    uint32_t pp = po + 12u * (uint32_t)s;
    if (pp + 12 > (uint32_t)len || u2w_le32(buf + pp) == -1) return NULL;
    return buf + pp;
}
/* dr2roads.c sdHeightOnPlane */
static int32_t u2w_height(const U2WCtx* c, const uint8_t* pl, int32_t x, int32_t z) {
    int32_t surf = u2w_le16(pl), a = u2w_le16(pl + 2), b = u2w_le16(pl + 4), cc = u2w_le16(pl + 6), d = u2w_le32(pl + 8);
    if (((d >> 1) ^ d) & 0x40000000) return d ^ 0x40000000;
    if ((surf & 0xE000) == 0x4000 && b == 0) {
        int32_t k = (surf & 0x1FFF) - 32;
        if (k >= 0 && k < c->ncurve) {
            const int32_t* cv = c->curves + 4 * k;
            int32_t ang = u2w_ratan2(c, cv[1] - z, cv[0] - x);
            return (cv[2] * ((ang + 2048) & 0xFFF)) / 4096 - cv[3];
        }
    }
    if (b) {
        if (b == 0x4000) return -d;
        int32_t lx = a * (((x - 512) & 0xFFFF) + 512), ly = cc * (((z - 512) & 0xFFFF) + 512);
        return -d - (lx + ly) / b;
    }
    return 0;
}
/* FindSurfaceD2 (U2SimWorld.surface) */
static int u2w_surface_cb(void* u, const int32_t pos[3], int32_t normal[3], int32_t point[3]) {
    const U2WCtx* c = (const U2WCtx*)u;
    const uint8_t* pl = u2w_cell(c, pos[0], pos[2], pos[1]);
    point[0] = pos[0]; point[2] = pos[2];
    if (!pl) { point[1] = -2048; normal[0] = 0; normal[1] = 4096; normal[2] = 0; return -1; }   /* sea_plane */
    int32_t surf = u2w_le16(pl);
    if (c->bridges && surf >= 16 && surf < 32) {
        /* event.c EventSurface, GameLevel 0 (Chicago bridge leaf i = surface & 0xFFEF) */
        int i = surf & 0xFFEF;
        const int32_t* e = u2w_bridge_tab[(i >> 1) & 7];
        int32_t dist = e[3] ? pos[0] : pos[2], piv = (i & 1) ? e[2] : e[0], end = e[1];
        int32_t rot = c->ev_rot ? c->ev_rot[i & 15] : 0, sn = U2W_SIN(c, rot), cs = U2W_COS(c, rot);
        int32_t d1 = (end - piv) * cs, d2 = dist - piv;
        if ((d1 < 0 ? -d1 : d1) < (d2 < 0 ? -d2 : d2) * 4096) { point[1] = -2048; normal[0] = 0; normal[1] = 4096; normal[2] = 0; return 9; }
        int32_t d = d2 * sn / cs;
        if (d2 > 1024 && pos[1] + 200 < d) { point[1] = -2048; normal[0] = 0; normal[1] = 4096; normal[2] = 0; return 9; }
        point[1] = d;                                   /* plane->d ^= 0x40000000: a direct height */
        normal[0] = e[3] ? -sn : 0; normal[1] = cs; normal[2] = e[3] ? 0 : -sn;   /* (a, b, c) >> 2 = (-4 sin, 4 cos, ..) >> 2 */
        return surf;
    }
    point[1] = u2w_height(c, pl, pos[0], pos[2]);
    int32_t b = u2w_le16(pl + 4);
    if (b == 0) { normal[0] = 0; normal[1] = 4096; normal[2] = 0; }
    else { normal[0] = u2w_le16(pl + 2) >> 2; normal[1] = b >> 2; normal[2] = u2w_le16(pl + 6) >> 2; }
    return surf;
}

/* the u2_world asset: 'U2W1', n_models, n_objects; models n x (index, flags2, shape_flags, bounding_sphere, num_boxes,
 * num_boxes x COLLISION_PACKET 10 shorts); objects n x (x, y, z, yang, model) int32, in cell-list order */
static int u2w_cell_of(int32_t x, int32_t z) { return (((x >> 11) & (U2W_GRIDN - 1)) * U2W_GRIDN) + ((z >> 11) & (U2W_GRIDN - 1)); }
static void u2w_world_free(U2WCtx* c) {
    free(c->obj); free(c->cellhead); free(c->next);
    c->obj = NULL; c->cellhead = NULL; c->next = NULL; c->nobj = 0; c->maxsph = 0;
    memset(c->mdl, 0, sizeof c->mdl);
}
static int u2w_world_init(U2WCtx* c, const uint8_t* w, long n) {
    u2w_world_free(c);
    if (!w || n < 12 || memcmp(w, "U2W1", 4) != 0) return 0;
    int32_t nm = u2w_le32(w + 4), no = u2w_le32(w + 8);
    const uint8_t* p = w + 12; const uint8_t* end = w + n;
    for (int i = 0; i < nm; i++) {
        if (p + 20 > end) return 0;
        int32_t idx = u2w_le32(p), nb = u2w_le32(p + 16);
        if (p + 20 + 20 * nb > end) return 0;
        if (idx >= 0 && idx < 2048) { c->mdl[idx].flags2 = u2w_le32(p + 4); c->mdl[idx].shape = u2w_le32(p + 8); c->mdl[idx].sphere = u2w_le32(p + 12); c->mdl[idx].n = nb; c->mdl[idx].box = (const int16_t*)(p + 20); }
        if (u2w_le32(p + 12) > c->maxsph) c->maxsph = u2w_le32(p + 12);
        p += 20 + 20 * nb;
    }
    if (p + 20 * (long)no > end) return 0;
    c->obj = (U2WObj*)malloc(sizeof(U2WObj) * (size_t)(no ? no : 1));
    c->cellhead = (int*)malloc(sizeof(int) * U2W_GRIDN * U2W_GRIDN);
    c->next = (int*)malloc(sizeof(int) * (size_t)(no ? no : 1));
    if (!c->obj || !c->cellhead || !c->next) { u2w_world_free(c); return 0; }
    memset(c->cellhead, 0xFF, sizeof(int) * U2W_GRIDN * U2W_GRIDN);
    for (int i = 0; i < no; i++, p += 20) {
        U2WObj o = { u2w_le32(p), u2w_le32(p + 4), u2w_le32(p + 8), u2w_le32(p + 12), u2w_le32(p + 16) };
        if (o.model < 0 || o.model >= 2048 || c->mdl[o.model].n == 0) continue;
        c->obj[c->nobj] = o; c->next[c->nobj] = -1;
        c->nobj++;
    }
    for (int i = c->nobj - 1; i >= 0; i--) { int q = u2w_cell_of(c->obj[i].x, c->obj[i].z); c->next[i] = c->cellhead[q]; c->cellhead[q] = i; }
    return 1;
}
/* #161 (C456 part 9, called by the plugin under CHI_C456 / the harness with -lorry): Driver 2's CheckScenaryCollisions never meets
 * the LORRY placement D2 (-267466, 0, 247134) model 1196 - it sits only in cell sub-list level 100 (objcoll.c CollisionCopList:
 * cellLevel = events.camera ? events.draw : -1 -> cell.c GetFirstPackedCop stops at the first 0x4000 header in play); it only
 * makes the area spool LORRY for FindModelIdxWithName. The u2_world asset keeps it (simdata.py: d2cells.extract flattens the
 * sub-lists, CHI_C234_LEVEL100 keeps LORRY for C316's trucks) and Driver 1's world already moves it off the map (C316
 * u2_lorry_dummy_frame). The reference stream car crashed into it in 11 of 13 M6 chase variants (route 2304..3065) where
 * REDRIVER2's trace (devtest/infra79_r2 m6_c2) drives on. Moved off the map (x + 2,000,000: both box lists skip it, object
 * indices / smash ids unchanged). The other level-100-only boxes (doors, Havana's lift / ferry) are event stand-ins Driver 2
 * collides through EventCop: kept. Returns the number moved. */
static int u2w_drop_lorry(U2WCtx* c, int city) {
    int n = 0;
    if (city != 0 || !c->obj) return 0;
    for (int i = 0; i < c->nobj; i++)
        if (c->obj[i].x == -267466 && c->obj[i].z == 247134 && c->obj[i].model == 1196) { c->obj[i].x += 2000000; n++; }
    return n;
}
static int u2w_smashed(const U2WCtx* c, int32_t obj) {
    if (!c->smash_ids || !c->smash_n) return 0;
    int32_t m = *c->smash_n < c->smash_max ? *c->smash_n : c->smash_max;   /* (C446: the count runs on in the ring) */
    for (int32_t i = 0; i < m; i++) if (c->smash_ids[i] == obj) return 1;
    return 0;
}
/* damage_object (U2SimWorld.smash) */
static void u2w_smash_cb(void* u, int32_t obj) {
    U2WCtx* c = (U2WCtx*)u;
    if (!c->smash_ids || !c->smash_n || u2w_smashed(c, obj)) return;
    /* C446 (#403): Driver 2 has no limit here (debris.c damage_object takes every smashed object out of its cell: pcop->value =
     * 0xffff). Our list was full after 64: every later fence / bench stayed solid for the reference car although it had smashed it =
     * the reference bounced off Driver 2's route for good (only M38 smashes more: 133-249 per chase). Ring: the oldest goes */
    if (*c->smash_n >= c->smash_max) { if (c->smash_ring) { c->smash_ids[*c->smash_n % c->smash_max] = obj; (*c->smash_n)++; } return; }
    c->smash_ids[(*c->smash_n)++] = obj;
}
/* CheckScenaryCollisions' candidates (U2SimWorld.boxes): every object within its bounding sphere + 580 + speed, in
 * cell-list order, each COLLISION_PACKET as a BUILDING_BOX (offset rotated by the object's yang) */
static int u2w_boxes_cb(void* u, int32_t x, int32_t z, int32_t speed, U2Box* out, int max) {
    const U2WCtx* c = (const U2WCtx*)u;
    if (!c->cellhead) return 0;
    int n = 0, reach = (c->maxsph + 580 + speed) / 2048 + 1;
    static int list[4096]; int nl = 0;
    for (int dx = -reach; dx <= reach; dx++)
        for (int dz = -reach; dz <= reach; dz++)
            for (int i = c->cellhead[u2w_cell_of(x + dx * 2048, z + dz * 2048)]; i >= 0 && nl < 4096; i = c->next[i]) {
                if (((c->obj[i].x >> 11) - (x >> 11)) != dx || ((c->obj[i].z >> 11) - (z >> 11)) != dz) continue;   /* hash wrap */
                list[nl++] = i;
            }
    for (int a = 1; a < nl; a++) { int v = list[a], b = a - 1; while (b >= 0 && list[b] > v) { list[b + 1] = list[b]; b--; } list[b + 1] = v; }
    for (int q = 0; q < nl; q++) {
        const U2WObj* o = &c->obj[list[q]]; const U2WMdl* m = &c->mdl[o->model];
        int32_t ddx = o->x - x, ddz = o->z - z, sph = m->sphere + 580 + speed;
        if ((int64_t)ddx * ddx + (int64_t)ddz * ddz >= (int64_t)sph * sph) continue;
        for (int k = 0; k < m->n && n < max; k++) {
            const int16_t* cp = m->box + 10 * k;     /* type, xpos, ypos, zpos, flags, yang, empty, xsize, ysize, zsize */
            int32_t yang = -o->yang & 63, ang = yang * 64;
            int32_t m00 = U2W_COS(c, ang), m02 = U2W_SIN(c, ang), m20 = -U2W_SIN(c, ang), m22 = U2W_COS(c, ang);
            U2Box* b = &out[n++];
            b->x = o->x + (int32_t)(((int64_t)cp[1] * m00 + (int64_t)cp[3] * m20 + 2048) >> 12);
            b->y = o->y + cp[2];
            b->z = o->z + (int32_t)(((int64_t)cp[1] * m02 + (int64_t)cp[3] * m22 + 2048) >> 12);
            b->xsize = cp[9] >> 1; b->zsize = cp[7] >> 1; b->height = cp[8];
            b->theta = ((o->yang + cp[5]) * 64) & 0xFFF;
            b->flags2 = m->flags2; b->shape_flags = m->shape; b->smashed = u2w_smashed(c, list[q]); b->obj = list[q];
        }
    }
    return n;
}
/* the world callbacks for u2sim_init / u2sim_step */
static void u2w_bind(U2WCtx* c, U2SimWorld* w, int boxes) {
    memset(w, 0, sizeof *w);
    w->u = c; w->surface = u2w_surface_cb; w->boxes = boxes ? u2w_boxes_cb : NULL; w->smash = u2w_smash_cb;
    w->rcossin = c->rcossin; w->ratan = c->ratan; w->wetness = 0; w->cutscene = 0;
}
#endif
