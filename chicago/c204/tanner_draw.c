/* C204 stage 1c: Driver 2's 3D Tanner - TPK1 parser + skeleton (see tanner_draw.h). Integer-only, no libc. */
#include "tanner_draw.h"

enum { ROOT = 0, LOWERBACK, JOINT_1, NECK, HEAD, LSHOULDER, LELBOW, LHAND, LFINGERS, RSHOULDER, RELBOW, RHAND,
       RFINGERS, HIPS, LHIP, LKNEE, LFOOT, LTOE, RHIP, RKNEE, RFOOT, RTOE, JOINT };

/* Driver 2's Skel tree (motion_c.c Skel[].pParent) */
static const signed char k_parent[C204T_BONES] = {
    -1, ROOT, LOWERBACK, JOINT_1, NECK, JOINT_1, LSHOULDER, LELBOW, LHAND, JOINT_1, RSHOULDER, RELBOW, RHAND,
    ROOT, HIPS, LHIP, LKNEE, LFOOT, HIPS, RHIP, RKNEE, RFOOT, LOWERBACK };
/* Tanner's parts per bone (SetSkelModelPointers(TANNER_MODEL) + Skel[].pModel; pmTannerModels order = TPK order).
 * Driver 2 hangs FOOT_RIGHT on the left toe and FOOT_LEFT on the right one: kept as it is. */
const signed char c204t_bone_part[C204T_BONES] = {
    -1, -1, 0, 14, 1, -1, 8, 9, 10, -1, 2, 3, 4, -1, 15, 11, 12, 13, -1, 5, 6, 7, -1 };
/* Driver 2 lRoutes: the bone walk (each route starts at an already placed bone) */
static const signed char k_routes[5][8] = {
    { ROOT, LOWERBACK, HIPS, LHIP, LKNEE, LFOOT, LTOE, ROOT },
    { HIPS, RHIP, RKNEE, RFOOT, RTOE, ROOT, ROOT, ROOT },
    { LOWERBACK, JOINT_1, LSHOULDER, LELBOW, LHAND, LFINGERS, ROOT, ROOT },
    { JOINT_1, RSHOULDER, RELBOW, RHAND, RFINGERS, ROOT, ROOT, ROOT },
    { JOINT_1, NECK, HEAD, ROOT, ROOT, ROOT, ROOT, ROOT } };

static unsigned int u32le(const unsigned char* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((unsigned int)p[3] << 24); }
static int s16le(const unsigned char* p) { return (short)(p[0] | (p[1] << 8)); }
static int u16le(const unsigned char* p) { return p[0] | (p[1] << 8); }

static int tag_is(const unsigned char* p, const char* t) { return p[0] == t[0] && p[1] == t[1] && p[2] == t[2] && p[3] == t[3]; }

int c204t_parse(C204Tpk* t, const unsigned char* d, unsigned int size) {
    unsigned char* z = (unsigned char*)t;
    for (unsigned int k = 0; k < sizeof *t; k++) z[k] = 0;
    if (size < 8u || !tag_is(d, "TPK1")) return 0;
    unsigned int n = u32le(d + 4), p = 8;
    int have = 0;
    for (unsigned int c = 0; c < n; c++) {
        if (p + 8u > size) return 0;
        const unsigned char* id = d + p;
        unsigned int sz = u32le(d + p + 4), q = p + 8;
        if (sz > size - q) return 0;
        const unsigned char* b = d + q;
        if (tag_is(id, "INFO") && sz >= 12u) {
            t->scale = (int)u32le(b + 4);
            have |= 1;
        } else if (tag_is(id, "MDLS")) {
            unsigned int r = 0;
            for (int i = 0; i < C204T_PARTS && r + 4u <= sz; i++) {
                unsigned int ms = u32le(b + r);
                r += 4;
                if (ms > sz - r) return 0;
                if (ms >= 36u) {
                    const unsigned char* m = b + r;
                    unsigned int nv = (unsigned int)u16le(m + 12), np = (unsigned int)u16le(m + 14);
                    unsigned int vo = u32le(m + 16), po = u32le(m + 20);
                    if (nv > 64u || vo + 8u * nv > ms || po + C204T_POLY_SIZE * np > ms) return 0;
                    t->part[i].base = m; t->part[i].nverts = (int)nv; t->part[i].npolys = (int)np;
                    t->part[i].verts = m + vo; t->part[i].polys = m + po;
                }
                r += (ms + 3u) & ~3u;
            }
            have |= 2;
        } else if (tag_is(id, "TEXB") && sz >= 4u + 4096u + 64u) {
            if (u16le(b) != 128 || u16le(b + 2) != 64) return 0;
            t->texels = b + 4; t->clut[0] = b + 4 + 4096; t->clut[1] = b + 4 + 4096 + 32;
            have |= 4;
        } else if (tag_is(id, "MOCP") && sz >= 4u) {
            unsigned int cnt = u32le(b), r = 4;
            for (unsigned int i = 0; i < cnt && i < C204T_MOTIONS; i++) {
                if (r + 4u > sz) return 0;
                unsigned int ls = u32le(b + r);
                r += 4;
                if (ls > sz - r || ls < 146u + 144u || (ls - 146u) % 144u) return 0;
                t->motion[i] = b + r; t->frames[i] = (int)((ls - 146u) / 144u);
                r += (ls + 3u) & ~3u;
            }
            if (cnt >= C204T_MOTIONS) have |= 8;
        } else if (tag_is(id, "SNDT")) {
            t->snd = b; t->snd_size = sz;
        } else if (tag_is(id, "JERI")) {               /* C378 (#121): Jericho's 6 parts, MDLS layout */
            unsigned int r = 0;
            int k = 0;
            for (; k < 6 && r + 4u <= sz; k++) {
                unsigned int ms = u32le(b + r);
                r += 4;
                if (ms > sz - r || ms < 36u) break;
                const unsigned char* m = b + r;
                unsigned int nv = (unsigned int)u16le(m + 12), np = (unsigned int)u16le(m + 14);
                unsigned int vo = u32le(m + 16), po = u32le(m + 20);
                if (nv > 64u || vo + 8u * nv > ms || po + C204T_POLY_SIZE * np > ms) break;
                t->jpart[k].base = m; t->jpart[k].nverts = (int)nv; t->jpart[k].npolys = (int)np;
                t->jpart[k].verts = m + vo; t->jpart[k].polys = m + po;
                r += (ms + 3u) & ~3u;
            }
            if (k == 6) t->has_jeri |= 1;
        } else if (tag_is(id, "JTEX") && sz >= 2u) {   /* C378 (#121): Jericho's 3 textures + CLUTs */
            unsigned int cnt = (unsigned int)u16le(b), r = 2;
            unsigned int k = 0;
            for (; k < cnt && k < 3u && r + 4u <= sz; k++) {
                int w = (int)u16le(b + r), h = (int)u16le(b + r + 2);
                unsigned int bytes = (unsigned int)(w / 2 * h);
                if (w != 16 || h <= 0 || h > 64 || r + 4u + bytes + 32u > sz) break;
                t->jw[k] = w; t->jh[k] = h; t->jtex[k] = b + r + 4; t->jclut[k] = b + r + 4 + bytes;
                r += 4u + bytes + 32u;
            }
            if (k == 3u) t->has_jeri |= 2;
        }
        p = q + ((sz + 3u) & ~3u);
    }
    return have == 15;
}

/* ---- fixed-point matrices (GTE semantics: products >> 12) ------------------------------------------------------ */
typedef struct { int m[3][3]; } M3;
static int sat16(long long v) { return v > 32767 ? 32767 : v < -32768 ? -32768 : (int)v; }
static void mul(const M3* a, const M3* b, M3* o) {          /* gte_MulMatrix0: o = a x b, IR saturation */
    M3 r;
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++)
            r.m[i][j] = sat16(((long long)a->m[i][0] * b->m[0][j] + (long long)a->m[i][1] * b->m[1][j]
                               + (long long)a->m[i][2] * b->m[2][j]) >> 12);
    *o = r;
}
static void rot_v(const M3* a, const int v[3], int o[3]) {  /* rtv0 + stlvnl: MAC >> 12 */
    long long x = v[0], y = v[1], z = v[2];
    o[0] = (int)((a->m[0][0] * x + a->m[0][1] * y + a->m[0][2] * z) >> 12);
    o[1] = (int)((a->m[1][0] * x + a->m[1][1] * y + a->m[1][2] * z) >> 12);
    o[2] = (int)((a->m[2][0] * x + a->m[2][1] * y + a->m[2][2] * z) >> 12);
}
static void rx(const short* rcs, int a, M3* o) {
    int s = rcs[(a & 4095) * 2], c = rcs[(a & 4095) * 2 + 1];
    M3 r = { { { 4096, 0, 0 }, { 0, c, -s }, { 0, s, c } } }; *o = r;
}
static void ry(const short* rcs, int a, M3* o) {
    int s = rcs[(a & 4095) * 2], c = rcs[(a & 4095) * 2 + 1];
    M3 r = { { { c, 0, s }, { 0, 4096, 0 }, { -s, 0, c } } }; *o = r;
}
static void rz(const short* rcs, int a, M3* o) {
    int s = rcs[(a & 4095) * 2], c = rcs[(a & 4095) * 2 + 1];
    M3 r = { { { c, -s, 0 }, { s, c, 0 }, { 0, 0, 4096 } } }; *o = r;
}
/* PsyQ RotMatrixYXZ: Ry . Rx . Rz */
static void rot_yxz(const short* rcs, int x, int y, int z, M3* o) {
    M3 a, b, c; ry(rcs, y, &a); rx(rcs, x, &b); rz(rcs, z, &c); mul(&a, &b, o); mul(o, &c, o);
}
/* Driver 2 RotMatrixZYX_gte: Rz . Ry . Rx (variant 1: Rx . Ry . Rz, test switch) */
static void rot_zyx(const short* rcs, int x, int y, int z, int variant, M3* o) {
    M3 a, b, c;
    if (variant == 1) { rx(rcs, x, &a); ry(rcs, y, &b); rz(rcs, z, &c); }
    else { rz(rcs, z, &a); ry(rcs, y, &b); rx(rcs, x, &c); }
    mul(&a, &b, o); mul(o, &c, o);
}

void c204t_pose(const C204Tpk* t, const short* rcs, int motion, int frame, int dir_x, int dir_y, int dir_z,
                int head_rot, int reverse_y, int variant, C204TPose* out) {
    out->nverts = 0;
    for (int i = 0; i < C204T_BONES; i++) { out->first[i] = -1; out->part[i] = -1; }
    if (motion < 0 || motion >= C204T_MOTIONS || !t->motion[motion]) return;
    const unsigned char* mo = t->motion[motion];
    if (frame < 0) frame = 0;
    if (frame >= t->frames[motion]) frame = t->frames[motion] - 1;
    const unsigned char* fr = mo + 146 + 144 * frame;
    int orig[C204T_BONES][3], rot[C204T_BONES][3], off[C204T_BONES][3];
    /* SetupTannerSkeleton: root = this frame's position / rotation, bones 1..22 = bind positions + frame rotations */
    for (int k = 0; k < 3; k++) { orig[ROOT][k] = s16le(fr + 2 * k); rot[ROOT][k] = s16le(fr + 6 + 2 * k); }
    for (int i = 1; i < C204T_BONES; i++)
        for (int k = 0; k < 3; k++) { orig[i][k] = s16le(mo + 14 + 6 * (i - 1) + 2 * k); rot[i][k] = s16le(fr + 12 + 6 * (i - 1) + 2 * k); }
    off[ROOT][0] = off[ROOT][1] = off[ROOT][2] = 0;
    off[LOWERBACK][0] = orig[LOWERBACK][0]; off[LOWERBACK][1] = -orig[LOWERBACK][1]; off[LOWERBACK][2] = -orig[LOWERBACK][2];
    int sc = t->scale > 0 ? t->scale : 100;
    for (int i = 2; i < C204T_BONES; i++) {
        int p = k_parent[i];
        off[i][0] = orig[i][0] - orig[p][0];
        off[i][1] = orig[p][1] - orig[i][1];
        off[i][2] = orig[p][2] - orig[i][2];
        if (i == JOINT_1) {                         /* bodyShiftValue 8 / torsoShiftValue -2 (Driver 2 units) */
            int bs = t->body_shift ? t->body_shift : 8, ts = t->body_shift ? t->torso_shift : -2;   /* (C378: Jericho 14 / -7) */
            off[i][1] -= (bs * sc + 50) / 100;
            off[i][2] -= (ts * sc + (ts < 0 ? -50 : 50)) / 100;
        }
    }
    /* newRotateBones: per bone the parent's chain matrix x the parent's frame rotation */
    M3 store[C204T_BONES];
    int curr[C204T_BONES][3];
    rot_yxz(rcs, dir_x & 4095, dir_y & 4095, dir_z & 4095, &store[ROOT]);
    int vj[C204T_BONES][3];
    vj[ROOT][0] = orig[ROOT][0]; vj[ROOT][1] = -orig[ROOT][1]; vj[ROOT][2] = orig[ROOT][2];
    int n = 0;
    for (int r = 0; r < 5; r++) {
        for (int j = 1; j < 8; j++) {
            int id = k_routes[r][j], prev = k_routes[r][j - 1];
            if (id == ROOT) break;
            int p = k_parent[id], a[3];
            if (!reverse_y || p != ROOT) { a[0] = -rot[p][0]; a[1] = rot[p][1]; a[2] = rot[p][2]; }
            else { a[0] = rot[p][0]; a[1] = -rot[p][1]; a[2] = rot[p][2]; }
            if (id == HEAD) a[1] -= head_rot;
            M3 s, o;
            rot_zyx(rcs, a[0], a[1], a[2], variant, &s);
            mul(&store[p], &s, &o);
            rot_v(&o, off[id], curr[id]);
            /* newShowTanner: joint = previous joint on the route + the rotated offset; part vertices hang on it */
            for (int k = 0; k < 3; k++) vj[id][k] = vj[prev][k] + curr[id][k];
            int part = c204t_bone_part[id];
            if (part >= 0 && t->part[part].nverts > 0 && n + t->part[part].nverts <= C204T_MAXVERT) {
                const C204TModel* m = &t->part[part];
                out->first[id] = n; out->part[id] = part;
                for (int c = 0; c < m->nverts; c++) {
                    int v[3], w[3];
                    for (int k = 0; k < 3; k++) v[k] = s16le(m->verts + 8 * c + 2 * k) + off[id][k];
                    rot_v(&o, v, w);
                    for (int k = 0; k < 3; k++) out->v[n][k] = w[k] + vj[prev][k];
                    n++;
                }
            }
            store[id] = o;
        }
    }
    for (int i = 0; i < C204T_BONES; i++)
        for (int k = 0; k < 3; k++) out->joint[i][k] = (i == ROOT || i == JOINT) ? vj[ROOT][k] : vj[i][k];
    out->nverts = n;
}
