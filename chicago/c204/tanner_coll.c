/* C204 (d): Driver 2's Tanner collision (Infrastructure #30, 06.11.2026), integer-only, no libc (mipsel-ready, M8).
 *
 * Driver 2 (REDRIVER2 bcollide.c bcollided2d / bFindCollisionPoint, objcoll.c CheckScenaryCollisions /
 * QuickBuildingCollisionCheck, bcollide.c CarBuildingCollision, pedest.c TannerCollision / TannerCarCollisionCheck),
 * re-implemented from the rules: two 2D boxes (centre, heading, half lengths along the heading [0] and across it [1]),
 * separating-axis test on the 4 axes, then the smallest penetration along one axis pushes Tanner out.
 * With zero velocities (Tanner's collider has none) Driver 2's bFindCollisionTime leaves the boxes where they are, so the
 * push is: position += penetration x normal (buildings: the normal turned away from the building; cars: the same). */
#ifndef C204_TANNER_COLL_C
#define C204_TANNER_COLL_C
#include "tanner.h"

typedef struct C204Box2 {
    c204_s32 x, z;              /* centre */
    c204_s32 theta;             /* heading 0..4095 */
    c204_s32 len[2];            /* half lengths: [0] along the heading, [1] across */
    c204_s32 ax[2][2];          /* axes (x, z) per index, 4096 = 1 (filled by c204_bcollided2d) */
    c204_s32 dist[2], limit[2];
    int tanner;                 /* Driver 2 isCameraOrTanner (no car-barrier push rule) */
} C204Box2;

static c204_s32 c2_sin(const c204_s16* rcs, c204_s32 a) { return rcs[(a & 4095) * 2]; }
static c204_s32 c2_cos(const c204_s16* rcs, c204_s32 a) { return rcs[(a & 4095) * 2 + 1]; }
static c204_s32 c2_fixedh(c204_s32 v) { return (v + 2048) >> 12; }
static c204_s32 c2_abs(c204_s32 v) { return v < 0 ? -v : v; }

/* bcollided2d: 1 = the boxes overlap; fills axes / dist / limit; *overlap (optional) as Driver 2's camera overlap */
static int c204_bcollided2d(C204Box2* b, const c204_s16* rcs, c204_s32* overlap)
{
    c204_s32 dtheta = b[1].theta - b[0].theta, as, ac, dx, dz;
    int i, j, k;
    for (i = 0; i < 2; i++) {
        as = c2_sin(rcs, b[i].theta);
        ac = c2_cos(rcs, b[i].theta);
        b[i].ax[0][0] = as; b[i].ax[0][1] = ac;          /* axis 0 = heading (sin, cos) */
        b[i].ax[1][0] = ac; b[i].ax[1][1] = -as;         /* axis 1 = across */
    }
    as = c2_sin(rcs, dtheta & 2047);
    ac = c2_sin(rcs, (dtheta + 1024) & 2047);
    dx = b[0].x - b[1].x;
    dz = b[0].z - b[1].z;
    k = 0;
    for (i = 1; i >= 0; i--, k++) {
        for (j = 1; j >= 0; j--) {
            b[i].dist[j] = c2_fixedh(b[i].ax[j][0] * dx + b[i].ax[j][1] * dz);
            b[i].limit[j] = b[i].len[j] + c2_fixedh(b[k].len[j] * ac + b[k].len[1 - j] * as);
            if (b[i].dist[j] < -b[i].limit[j] || b[i].dist[j] > b[i].limit[j])
                return 0;
        }
    }
    if (overlap) {
        c204_s32 fe, tmp, xo, zo;
        fe = c2_abs(c2_abs(b[1].dist[0]) - c2_abs(b[1].limit[0]));
        tmp = c2_abs(c2_fixedh(b[0].ax[0][0] * b[1].ax[0][0] + b[0].ax[0][1] * b[1].ax[0][1]));
        xo = tmp > 10 ? fe * 4096 / tmp : -1;
        fe = c2_abs(c2_abs(b[1].dist[1]) - c2_abs(b[1].limit[1]));
        tmp = c2_abs(c2_fixedh(b[0].ax[0][0] * b[1].ax[1][0] + b[0].ax[0][1] * b[1].ax[1][1]));
        zo = tmp > 10 ? fe * 4096 / tmp : xo;
        *overlap = xo <= -1 ? zo : (zo < xo ? zo : xo);
    }
    return 1;
}

/* bFindCollisionPoint (normal + penetration only: Tanner needs no hit point) */
static void c204_bfind_point(const C204Box2* b, c204_s32* pen, c204_s32* nx, c204_s32* nz)
{
    int i, k, besti = 0, bestk = 0, sign = 0, barrier = 0;
    c204_s32 smallest = b[0].limit[0] + 1, upper, lower;
    if (!b[0].tanner && !b[1].tanner && (b[1].len[1] >= b[1].len[0] * 4 || b[1].len[0] >= b[1].len[1] * 4))
        barrier = 1;
    for (i = 1; i >= 0; i--)
        for (k = 1; k >= 0; k--) {
            upper = b[i].limit[k] - b[i].dist[k];
            lower = b[i].dist[k] + b[i].limit[k];
            if (smallest > upper) { sign = i == 1 ? 1 : -1; smallest = upper; besti = i; bestk = k; }
            if (smallest > lower) { sign = i == 1 ? -1 : 1; smallest = lower; besti = i; bestk = k; }
        }
    if (barrier)
        for (k = 1; k >= 0; k--) {
            upper = b[1].limit[k] - b[1].dist[k];
            lower = b[1].dist[k] + b[1].limit[k];
            if (upper < lower && b[1].len[k] < b[1].len[1 - k] * 4) { besti = 1; sign = 1; bestk = k; }
            if (lower < upper && b[1].len[k] < b[1].len[1 - k] * 4) { besti = 1; sign = -1; bestk = k; }
        }
    if (besti != 0)
        sign = -sign;
    *pen = smallest;
    *nx = b[besti].ax[bestk][0] * sign;
    *nz = b[besti].ax[bestk][1] * sign;
}

/* CarBuildingCollision for Tanner's collider: building box (centre bx/bz, heading, half sizes xs / zs, centre height by
 * (Driver 2 BUILDING_BOX pos.vy, y down) and height h); ty = Tanner's pelvis height (y up), half = his box half size.
 * Pushes (*x, *z) out; returns 1 when it collided. */
static int c204_push_building(c204_s32* x, c204_s32* z, c204_s32 ty, c204_s32 dir, c204_s32 half,
                              c204_s32 bx, c204_s32 by, c204_s32 bz, c204_s32 btheta, c204_s32 xs, c204_s32 zs, c204_s32 h,
                              const c204_s16* rcs)
{
    C204Box2 b[2];
    c204_s32 pen, nx, nz;
    if (c2_abs(ty + by) > (h >> 1))
        return 0;
    b[0].x = *x; b[0].z = *z; b[0].theta = dir & 4095; b[0].len[0] = half; b[0].len[1] = half; b[0].tanner = 1;
    b[1].x = bx; b[1].z = bz; b[1].theta = btheta & 4095; b[1].len[0] = xs; b[1].len[1] = zs; b[1].tanner = 0;
    if (!c204_bcollided2d(b, rcs, 0))
        return 0;
    c204_bfind_point(b, &pen, &nx, &nz);
    *x += c2_fixedh(pen * -nx);                          /* Driver 2 turns the normal away from the building */
    *z += c2_fixedh(pen * -nz);
    return 1;
}

/* QuickBuildingCollisionCheck: 1 = a (l x w) box at (x, z) overlaps the building box grown by 'grow' */
static int c204_quick_building(c204_s32 x, c204_s32 y, c204_s32 z, c204_s32 dir, c204_s32 l, c204_s32 w, c204_s32 grow,
                               c204_s32 bx, c204_s32 by, c204_s32 bz, c204_s32 btheta, c204_s32 xs, c204_s32 zs, c204_s32 h,
                               const c204_s16* rcs)
{
    C204Box2 b[2];
    if (c2_abs(y + by) >= (h / 2))
        return 0;
    b[0].x = x; b[0].z = z; b[0].theta = dir & 4095; b[0].len[0] = l; b[0].len[1] = w; b[0].tanner = 1;
    b[1].x = bx; b[1].z = bz; b[1].theta = btheta & 4095; b[1].len[0] = xs + grow; b[1].len[1] = zs + grow; b[1].tanner = 0;
    return c204_bcollided2d(b, rcs, 0);
}

/* TannerCarCollisionCheck, one car: test box (tx, tz) half 'half'; car box (cx, cz, heading, half length / width).
 * quick: 1 = only report the overlap. Else pushes (*px, *pz) (the collider, already moved by the buildings) out of the
 * car. Returns 1 on overlap. */
static int c204_push_car(c204_s32 tx, c204_s32 tz, c204_s32 tdir, c204_s32 half, c204_s32* px, c204_s32* pz,
                         c204_s32 cx, c204_s32 cz, c204_s32 cdir, c204_s32 half_l, c204_s32 half_w, int quick,
                         const c204_s16* rcs)
{
    C204Box2 b[2];
    c204_s32 pen, nx, nz;
    b[0].x = tx; b[0].z = tz; b[0].theta = tdir & 4095; b[0].len[0] = half; b[0].len[1] = half; b[0].tanner = 1;
    b[1].x = cx; b[1].z = cz; b[1].theta = cdir & 4095; b[1].len[0] = half_l; b[1].len[1] = half_w; b[1].tanner = 0;
    if (!c204_bcollided2d(b, rcs, 0))
        return 0;
    if (quick)
        return 1;
    c204_bfind_point(b, &pen, &nx, &nz);
    *px += c2_fixedh(pen * -nx);
    *pz += c2_fixedh(pen * -nz);
    return 1;
}
#endif
