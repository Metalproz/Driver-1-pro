/* C204 stage 1c: Driver 2's 3D Tanner - TPK1 asset parser + skeleton (Infrastructure #28, 06.11.2026).
 *
 * Re-implements Driver 2's motion_c.c skeleton (SetupTannerSkeleton / newRotateBones / StoreVertexLists / newShowTanner
 * logic; REDRIVER2 read as the reference, nothing copied) on the TPK1 file written by chicago/tanner_asset.py
 * (16 body parts x1.32, TAN8F / TANFLIP3 block, motion capture lumps 0-7 x1.32, VOICES2 bank 66).
 * Integer-only, no libc: the same file is host plugin code now and guest (mipsel) code for M8.
 *
 * Output of c204t_pose: every part vertex as an offset from the pedestrian position (Driver 2 ped space = PSX world
 * axes, y DOWN), already rotated by Tanner's heading / lean and the animation frame. The drawer adds the position and
 * projects with the camera. */
#ifndef C204_TANNER_DRAW_H
#define C204_TANNER_DRAW_H
#ifdef __cplusplus
extern "C" {
#endif

#define C204T_PARTS     17          /* pmTannerModels[0..16] (BAG absent in every D2 city) */
#define C204T_BONES     23
#define C204T_MOTIONS   8
#define C204T_MAXVERT   256         /* Driver 2 vTannerList holds 210 */
#define C204T_POLY_SIZE 20u         /* Driver 2 POLYFT3 / POLYFT4: id, set, tex, spare, v0..v3, uv0..uv3, colour */

typedef struct C204TModel {
    const unsigned char* base;      /* Driver 2 MODEL (36-byte header) */
    int nverts, npolys;
    const unsigned char* verts;     /* SVECTOR x, y, z, pad (8 bytes) */
    const unsigned char* polys;     /* FT3 (id 20) / FT4 (id 21), C204T_POLY_SIZE bytes each (+ colour word) */
} C204TModel;

typedef struct C204Tpk {
    int scale;                      /* 132 = Driver 1 world (x1.32) */
    C204TModel part[C204T_PARTS];   /* nverts 0 = absent */
    const unsigned char* motion[C204T_MOTIONS];
    int frames[C204T_MOTIONS];      /* frames in the lump */
    const unsigned char* texels;    /* 128 x 64 4-bit, 64 bytes per row (TAN8F u 0..63, TANFLIP3 u 64..127) */
    const unsigned char* clut[2];   /* 16 x 16-bit each */
    const unsigned char* snd;       /* VOICES2 bank 66 as stored */
    unsigned int snd_size;
    /* C378 (Infrastructure #121): Driver 2's Jericho (OTHER_MODEL) parts + textures (TPK chunks JERI / JTEX; absent = 0) */
    int has_jeri;
    C204TModel jpart[6];            /* JERI_TORSO, HEAD, U_ARM_LEFT, L_ARM_LEFT, U_ARM_RIGHT, L_ARM_RIGHT */
    const unsigned char* jtex[3];   /* JERICOAT, SIDEFACE, FRNTFACE: rows of jw / 2 bytes (4-bit) */
    int jw[3], jh[3];
    const unsigned char* jclut[3];  /* 16 x 16-bit each */
    int body_shift, torso_shift;    /* motion_c.c bodyShiftValue / torsoShiftValue (Driver 2 units; 0 / 0 = Tanner's 8 / -2) */
} C204Tpk;

typedef struct C204TPose {
    int nverts;
    int first[C204T_BONES];         /* first vertex of the bone's part, -1 = no part */
    int part[C204T_BONES];          /* part index (C204Tpk.part), -1 = none */
    int v[C204T_MAXVERT][3];        /* offsets from the ped position, y down */
    int joint[C204T_BONES][3];      /* joint positions (vJPos), same space */
} C204TPose;

/* Parse a TPK1 blob (kept by the caller). 1 = ok. */
int c204t_parse(C204Tpk* t, const unsigned char* data, unsigned int size);

/* Driver 2 DrawTanner skeleton for one frame. motion = motion lump (0 WALK .. 7 SIT; Driver 2 keeps the last
 * SetupPedMotionData type: STOPPING keeps WALK); frame = frame1 (clamped to the lump); dir_* = ped dir (vy = heading
 * 0..4095, vz = running lean); head_rot = head turn; reverse_y = Driver 2 bReverseYRotation (getting out on the
 * passenger-side test); rcossin = 4096 x (sin, cos). variant = 0 (test switch for the bone rotation order). */
void c204t_pose(const C204Tpk* t, const short* rcossin, int motion, int frame, int dir_x, int dir_y, int dir_z,
                int head_rot, int reverse_y, int variant, C204TPose* out);

/* Bone draw order (Driver 2 newShowTanner: bones 1..21 in index order, those with a part). */
extern const signed char c204t_bone_part[C204T_BONES];

#ifdef __cplusplus
}
#endif
#endif
