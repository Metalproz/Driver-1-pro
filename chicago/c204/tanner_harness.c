/* C204 1c offline harness (Infrastructure #28): poses Driver 2's Tanner from a TPK1 file with tanner_draw.c (the plugin's
 * own skeleton code) and software-renders every motion / frame into one contact sheet (PPM, textured with the TPK block).
 *   tanner_harness TPK OUT.ppm [variant 0|1] [yaw 0..4095] [step]
 * Rows = motions 0..7 (WALK RUN BACK GETINCAR GETOUTCAR TIME PRESSBUTTON SIT), columns = frames (every 'step'). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "tanner_draw.c"

#define CW 96
#define CH 150
static short rcs[4096 * 2];
static unsigned char* img;
static float* zb;
static int W, H;

static void put(int x, int y, float z, int r, int g, int b) {
    if (x < 0 || y < 0 || x >= W || y >= H || zb[y * W + x] <= z) return;
    zb[y * W + x] = z;
    img[3 * (y * W + x)] = (unsigned char)r; img[3 * (y * W + x) + 1] = (unsigned char)g; img[3 * (y * W + x) + 2] = (unsigned char)b;
}
static const C204Tpk* T;
static void texel(int u, int v, int* r, int* g, int* b, int* tr) {
    u &= 127; v &= 63;
    int slot = u >= 64, ix = T->texels[v * 64 + (u >> 1)];
    ix = (u & 1) ? ix >> 4 : ix & 15;
    int c = T->clut[slot][2 * ix] | (T->clut[slot][2 * ix + 1] << 8);
    *tr = c == 0;
    *r = (c & 31) << 3; *g = ((c >> 5) & 31) << 3; *b = ((c >> 10) & 31) << 3;
}
static void tri(float x0, float y0, float z0, float x1, float y1, float z1, float x2, float y2, float z2,
                int u0, int v0, int u1, int v1, int u2, int v2) {
    float minx = fminf(x0, fminf(x1, x2)), maxx = fmaxf(x0, fmaxf(x1, x2));
    float miny = fminf(y0, fminf(y1, y2)), maxy = fmaxf(y0, fmaxf(y1, y2));
    float area = (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0);
    if (fabsf(area) < 1e-6f) return;
    if (minx < 0) minx = 0;
    if (miny < 0) miny = 0;
    if (maxx > W - 1) maxx = (float)(W - 1);
    if (maxy > H - 1) maxy = (float)(H - 1);
    for (int y = (int)floorf(miny); y <= (int)ceilf(maxy); y++)
        for (int x = (int)floorf(minx); x <= (int)ceilf(maxx); x++) {
            float px = x + 0.5f, py = y + 0.5f;
            float w0 = ((x1 - px) * (y2 - py) - (x2 - px) * (y1 - py)) / area;
            float w1 = ((x2 - px) * (y0 - py) - (x0 - px) * (y2 - py)) / area;
            float w2 = 1.0f - w0 - w1;
            if (w0 < 0 || w1 < 0 || w2 < 0) continue;
            int u = (int)(w0 * u0 + w1 * u1 + w2 * u2), v = (int)(w0 * v0 + w1 * v1 + w2 * v2), r, g, b, tr;
            texel(u, v, &r, &g, &b, &tr);
            if (tr) continue;
            put(x, y, w0 * z0 + w1 * z1 + w2 * z2, r, g, b);
        }
}

int main(int argc, char** argv) {
    if (argc < 3) { fprintf(stderr, "usage: tanner_harness TPK OUT.ppm [variant] [yaw] [step]\n"); return 2; }
    int variant = argc > 3 ? atoi(argv[3]) : 0, yaw = argc > 4 ? atoi(argv[4]) : 512, step = argc > 5 ? atoi(argv[5]) : 2;
    FILE* f = fopen(argv[1], "rb");
    if (!f) return 1;
    fseek(f, 0, SEEK_END); long sz = ftell(f); fseek(f, 0, SEEK_SET);
    unsigned char* d = malloc((size_t)sz);
    if (fread(d, 1, (size_t)sz, f) != (size_t)sz) return 1;
    fclose(f);
    static C204Tpk t;
    if (!c204t_parse(&t, d, (unsigned)sz)) { fprintf(stderr, "bad tpk\n"); return 1; }
    T = &t;
    for (int i = 0; i < 4096; i++) {
        rcs[2 * i] = (short)lround(4096.0 * sin(2 * M_PI * i / 4096.0));
        rcs[2 * i + 1] = (short)lround(4096.0 * cos(2 * M_PI * i / 4096.0));
    }
    int cols = 0;
    for (int m = 0; m < 8; m++) { int c = (t.frames[m] + step - 1) / step; if (c > cols) cols = c; }
    W = cols * CW; H = 8 * CH;
    img = calloc((size_t)W * H, 3); zb = malloc(sizeof(float) * W * H);
    for (int i = 0; i < W * H; i++) { zb[i] = 1e30f; img[3 * i] = 40; img[3 * i + 1] = 60; img[3 * i + 2] = 70; }
    float cy = (float)cos(2 * M_PI * yaw / 4096.0), sy = (float)sin(2 * M_PI * yaw / 4096.0);
    static C204TPose p;
    for (int m = 0; m < 8; m++) {
        for (int fr = 0, col = 0; fr < t.frames[m]; fr += step, col++) {
            c204t_pose(&t, rcs, m, fr, 0, 0, 0, 0, 0, variant, &p);
            float ox = col * CW + CW / 2.0f, oy = m * CH + CH * 0.5f;
            float sx[C204T_MAXVERT], sy2[C204T_MAXVERT], sz2[C204T_MAXVERT];
            for (int i = 0; i < p.nverts; i++) {
                float x = (float)p.v[i][0], y = (float)p.v[i][1], z = (float)p.v[i][2];
                float rx2 = x * cy - z * sy, rz2 = x * sy + z * cy;
                sx[i] = ox + rx2 * 0.30f; sy2[i] = oy + y * 0.30f; sz2[i] = rz2;
            }
            for (int b = 1; b < C204T_BONES - 1; b++) {
                if (p.part[b] < 0) continue;
                const C204TModel* mo = &t.part[p.part[b]];
                int base = p.first[b];
                for (int k = 0; k < mo->npolys; k++) {
                    const unsigned char* q = mo->polys + C204T_POLY_SIZE * k;
                    int id = q[0] & 31, a = base + q[4], bb = base + q[5], c = base + q[6], dd = base + q[7];
                    tri(sx[a], sy2[a], sz2[a], sx[bb], sy2[bb], sz2[bb], sx[c], sy2[c], sz2[c], q[8], q[9], q[10], q[11], q[12], q[13]);
                    if (id == 21)
                        tri(sx[a], sy2[a], sz2[a], sx[c], sy2[c], sz2[c], sx[dd], sy2[dd], sz2[dd], q[8], q[9], q[12], q[13], q[14], q[15]);
                }
            }
            /* ground line (pelvis 130 x 1.32 above the ground) */
            for (int x = col * CW + 4; x < col * CW + CW - 4; x++) put(x, (int)(oy + 172 * 0.30f), 1e29f, 120, 120, 120);
        }
    }
    FILE* o = fopen(argv[2], "wb");
    fprintf(o, "P6\n%d %d\n255\n", W, H);
    fwrite(img, 1, (size_t)W * H * 3, o);
    fclose(o);
    printf("motions:"); for (int m = 0; m < 8; m++) printf(" %d", t.frames[m]); printf("  sheet %dx%d\n", W, H);
    return 0;
}
