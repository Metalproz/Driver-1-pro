/* gpu_hires.h - C334 (driver_personal, Infrastructure #106): host-only full-size texture replacement.
 *
 * A game that has to shrink 4-bit textures to fit the PS1's VRAM can hand the runtime tables of
 * (page-local position, size, hash of the shrunk texels, original texels). The runtime keeps a copy
 * of the texture area of VRAM (x 512..1023), finds those textures there after every CPU upload and
 * builds a 4x index image (8192 x 2048, one byte per texel, 255 = none) that the Vulkan renderer's
 * textured shader reads instead of the VRAM nibble. Off (default) = nothing allocated, nothing called. */
#ifndef GPU_HIRES_H
#define GPU_HIRES_H
#include <stdint.h>

#define GPU_HIRES_S   4          /* sub-texels per VRAM texel, each axis */
#define GPU_HIRES_X0  512        /* VRAM halfword x where the covered region starts */
#define GPU_HIRES_W4  2048       /* covered width in 4-bit texels (x 512..1023) */
#define GPU_HIRES_H   512

/* put(x4, y, w4, h, idx): write idx (w4*S x h*S bytes, row-major) into the index image at texel (x4, y) of the
 * covered region (x4 0..2047, y 0..511). */
typedef void (*gpu_hires_put_fn)(int x4, int y, int w4, int h, const uint8_t *idx);

void gpu_hires_enable(void);                      /* turn the feature on (before or after the renderer starts) */
int  gpu_hires_on(void);                          /* 1 = enabled and at least one table loaded */
int  gpu_hires_enabled(void);                     /* C831 (driver_personal #347): 1 = the Max Quality option activated it */
int  gpu_hires_load(const char *path);            /* add one <lev>.hrt.bin table; returns entries loaded */
/* a CPU upload of w x h halfwords at (x, y) (data = the uploaded words); re-matches and calls put */
void gpu_hires_upload(int x, int y, int w, int h, const uint16_t *data, gpu_hires_put_fn put);
/* VRAM changed by the GPU (copy / fill / draw): src = the new halfwords or NULL (unknown -> no match there) */
void gpu_hires_dirty(int x, int y, int w, int h, const uint16_t *src, int src_pitch, gpu_hires_put_fn put);
void gpu_hires_stats(char *out, int cap);         /* one-line counters for logs / the debug server */
/* C645 (driver_personal #210): the renderer's put could not deliver the indices (staging failure): called from inside put */
void gpu_hires_put_lost(void);
/* test aid (PSX_HIRES_VERIFY=1): every 120th call compares the copy with the CPU VRAM and logs any difference */
void gpu_hires_verify(const uint16_t *vram);

#endif
