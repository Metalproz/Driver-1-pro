/* rhi_shim.h - clean shim for the vendored MIT rhi_lib_vulkan.c (driver_personal C198, Q89).
 *
 * Written from the use sites in psxrecomp/third_party/beetle_rhi/rhi_lib_vulkan.c (MIT) and
 * driver_personal/design/C198_BEETLE_SHADER_SPEC.md section 7 only. The upstream headers this
 * replaces (rhi_lib_vulkan.h, rhi_intf.h, rhi_tt.h, rhi_defer.h, rhi_spirv_reflect.h, ...) are
 * GPL-2 and were never opened; every declaration here is our own, shaped by how the C file calls it.
 * Licence: as the runtime (PolyForm Noncommercial 1.0.0). Host-only (M8): the Beetle variant is a
 * desktop renderer; the PS1 path never sees it. */
#ifndef PSX_RHI_SHIM_H
#define PSX_RHI_SHIM_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <libretro.h>
#include <retro_inline.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- VRAM geometry (spec 7) ------------------------------------------------------------- */
#define FB_WIDTH      1024
#define FB_HEIGHT     512
#define BLOCK_WIDTH   8
#define BLOCK_HEIGHT  8
#define NUM_BLOCKS_X  (FB_WIDTH / BLOCK_WIDTH)
#define NUM_BLOCKS_Y  (FB_HEIGHT / BLOCK_HEIGHT)

#ifndef PATH_MAX_LENGTH
#define PATH_MAX_LENGTH 4096
#endif

/* Vulkan 1.0 headers dropped the *_RANGE_SIZE enumerants; the C file sizes tables with them. */
#ifndef VK_IMAGE_TYPE_RANGE_SIZE
#define VK_IMAGE_TYPE_RANGE_SIZE 3
#endif
#ifndef VK_IMAGE_VIEW_TYPE_RANGE_SIZE
#define VK_IMAGE_VIEW_TYPE_RANGE_SIZE 7
#endif

#define min_(a, b) ((a) < (b) ? (a) : (b))
#define max_(a, b) ((a) > (b) ? (a) : (b))

/* ---- rectangles ----------------------------------------------------------------------- */
typedef struct TTRect { uint32_t x, y, width, height; } TTRect;

static INLINE TTRect make_rect(uint32_t x, uint32_t y, uint32_t w, uint32_t h)
{
   TTRect r; r.x = x; r.y = y; r.width = w; r.height = h; return r;
}
static INLINE bool rect_eq(const TTRect *a, const TTRect *b)
{
   return a->x == b->x && a->y == b->y && a->width == b->width && a->height == b->height;
}
/* outer fully contains inner */
static INLINE bool rect_contains(const TTRect *outer, const TTRect *inner)
{
   return inner->x >= outer->x && inner->y >= outer->y &&
          inner->x + inner->width  <= outer->x + outer->width &&
          inner->y + inner->height <= outer->y + outer->height;
}
static INLINE bool rect_intersects(const TTRect *a, const TTRect *b)
{
   return a->x < b->x + b->width && b->x < a->x + a->width &&
          a->y < b->y + b->height && b->y < a->y + a->height;
}
/* a := bounding box of a and b */
static INLINE void rect_extend_bounding_box(TTRect *a, const TTRect *b)
{
   uint32_t x0 = min_(a->x, b->x), y0 = min_(a->y, b->y);
   uint32_t x1 = max_(a->x + a->width, b->x + b->width);
   uint32_t y1 = max_(a->y + a->height, b->y + b->height);
   a->x = x0; a->y = y0; a->width = x1 - x0; a->height = y1 - y0;
}
/* intersection (empty -> zero size at the clamped origin) */
static INLINE TTRect rect_scissor(const TTRect *r, const TTRect *s)
{
   TTRect o;
   uint32_t x0 = max_(r->x, s->x), y0 = max_(r->y, s->y);
   uint32_t x1 = min_(r->x + r->width, s->x + s->width);
   uint32_t y1 = min_(r->y + r->height, s->y + s->height);
   o.x = x0; o.y = y0;
   o.width  = x1 > x0 ? x1 - x0 : 0;
   o.height = y1 > y0 ? y1 - y0 : 0;
   return o;
}

/* ---- POD vectors: items / count / cap (the same shape as the C file's hand-written vectors) */
#define POD_VEC_DECLARE(Name, T)                                                                   \
   struct Name { T *items; int count; int cap; };                                                  \
   typedef struct Name Name;                                                                       \
   static INLINE void Name##_free_storage(struct Name *v)                                          \
   { free(v->items); v->items = NULL; v->count = 0; v->cap = 0; }                                  \
   static INLINE void Name##_destroy(struct Name *v) { Name##_free_storage(v); }                   \
   static INLINE int  Name##_size(const struct Name *v) { return v->count; }                       \
   static INLINE bool Name##_empty(const struct Name *v) { return v->count == 0; }                 \
   static INLINE void Name##_clear(struct Name *v) { v->count = 0; }                               \
   static INLINE T   *Name##_at(const struct Name *v, int i) { return &v->items[i]; }              \
   static INLINE T   *Name##_data(const struct Name *v) { return v->items; }                       \
   static INLINE T   *Name##_front(const struct Name *v) { return &v->items[0]; }                  \
   static INLINE T   *Name##_back(const struct Name *v) { return &v->items[v->count - 1]; }        \
   static INLINE void Name##_pop_back(struct Name *v) { if (v->count) v->count--; }                \
   static INLINE void Name##_push(struct Name *v, const T *valp)                                   \
   {                                                                                               \
      if (v->count >= v->cap) {                                                                    \
         int ncap = v->cap ? v->cap * 2 : 8;                                                       \
         T *ni = (T *)realloc(v->items, (size_t)ncap * sizeof(T));                                 \
         if (!ni) return;                                                                          \
         v->items = ni; v->cap = ncap;                                                             \
      }                                                                                            \
      v->items[v->count++] = *valp;                                                                \
   }                                                                                               \
   typedef int Name##_pod_vec_semicolon_sink

/* ---- texture modes / colour policy enums (values = spec 6.2, shared with the shaders) ---- */
typedef enum TextureMode {
   TextureMode_None = 0,
   TextureMode_Palette4bpp,
   TextureMode_Palette8bpp,
   TextureMode_ABGR1555
} TextureMode;

enum psx_internal_color_mode_e {
   PSX_INTERNAL_COLOR_16BPP = 0,
   PSX_INTERNAL_COLOR_32BPP = 1
};
enum dither_mode {
   DITHER_NATIVE   = 0,
   DITHER_UPSCALED = 1,
   DITHER_OFF      = 2
};
enum rhi_renderer_type { RHI_SOFTWARE = 0, RHI_OPENGL = 1, RHI_VULKAN = 2 };

/* ---- globals the C file reads (defined in gpu_vk_beetle_lib.c; our defaults = spec 5 P1) -- */
extern enum psx_internal_color_mode_e psx_internal_color_mode;
extern enum dither_mode psx_gpu_dither_mode;
extern int  filter_mode;
extern int  crop_overscan;
extern bool widescreen_hack;
extern int  widescreen_hack_aspect_ratio_setting;
extern int  aspect_ratio_setting;
extern bool content_is_pal;
extern retro_environment_t environ_cb;

/* ---- rhi_intf: geometry / timing helpers ---------------------------------------------- */
#define MEDNAFEN_CORE_GEOMETRY_BASE_W 320
#define MEDNAFEN_CORE_GEOMETRY_BASE_H 240
#define MEDNAFEN_CORE_GEOMETRY_MAX_W  700
#define MEDNAFEN_CORE_GEOMETRY_MAX_H  576
#define SOUND_FREQUENCY 44100
/* Crop window packed as start (low 16 bits) | width (high 16 bits), in GPU clocks. */
#define RHI_CROP_WIN_START(w) ((int)((w) & 0xFFFFu))
#define RHI_CROP_WIN_WIDTH(w) ((int)(((w) >> 16) & 0xFFFFu))
uint32_t rhi_common_crop_window(int crop_overscan, int32_t horiz_start, int32_t horiz_end);
float    rhi_common_get_aspect_ratio(bool pal, int crop_overscan, int first_visible, int last_visible,
                                     int aspect_ratio, bool vram_override, bool widescreen,
                                     int widescreen_ar);
double   rhi_common_get_timing_fps(void);
unsigned GPU_get_display_change_count(void);

/* ---- options ------------------------------------------------------------------------- */
#define BEETLE_OPT(name) "beetle_psx_hw_" #name

/* ---- trace / log --------------------------------------------------------------------- */
void rhi_shim_log(enum retro_log_level level, const char *fmt, ...);
#define TT_LOG(level, ...)         rhi_shim_log(level, __VA_ARGS__)
#define TT_LOG_VERBOSE(level, ...) ((void)0)
void tt_log_startup(const char *fmt, ...);
void tt_frame_advance(void);

/* ---- deferred ops before context_reset (our own queue) ------------------------------ */
typedef enum rhi_defer_kind {
   RHI_DEFER_SET_TEX_WINDOW,
   RHI_DEFER_SET_DRAW_OFFSET,
   RHI_DEFER_SET_DRAW_AREA,
   RHI_DEFER_SET_VRAM_FRAMEBUFFER_COORDS,
   RHI_DEFER_SET_HORIZONTAL_DISPLAY_RANGE,
   RHI_DEFER_SET_VERTICAL_DISPLAY_RANGE,
   RHI_DEFER_SET_DISPLAY_MODE,
   RHI_DEFER_LOAD_IMAGE,
   RHI_DEFER_TOGGLE_DISPLAY
} rhi_defer_kind;
typedef struct rhi_defer_op_t {
   rhi_defer_kind kind;
   union {
      struct { uint8_t tww, twh, twx, twy; } set_tex_window;
      struct { int16_t x, y; } set_draw_offset;
      struct { uint16_t x0, y0, x1, y1; } set_draw_area;
      struct { uint32_t xstart, ystart; } set_vram_framebuffer_coords;
      struct { uint16_t x1, x2; } set_horizontal_display_range;
      struct { uint16_t y1, y2; } set_vertical_display_range;
      struct { bool depth_24bpp, is_pal, is_480i; int width_mode; } set_display_mode;
      struct { uint16_t x, y, w, h; uint16_t *vram; bool mask_test, set_mask; } load_image;
      struct { bool status; } toggle_display;
   } u;
} rhi_defer_op_t;
typedef struct rhi_defer_queue_t { rhi_defer_op_t *ops; unsigned count; unsigned cap; } rhi_defer_queue_t;
typedef void (*rhi_defer_dispatch_t)(void *user, const rhi_defer_op_t *op);
unsigned rhi_defer_count(const rhi_defer_queue_t *q);
void rhi_defer_clear(rhi_defer_queue_t *q);
void rhi_defer_drain(rhi_defer_queue_t *q, rhi_defer_dispatch_t fn, void *user);
void rhi_defer_push_set_tex_window(rhi_defer_queue_t *q, uint8_t tww, uint8_t twh, uint8_t twx, uint8_t twy);
void rhi_defer_push_set_draw_offset(rhi_defer_queue_t *q, int16_t x, int16_t y);
void rhi_defer_push_set_draw_area(rhi_defer_queue_t *q, uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1);
void rhi_defer_push_set_vram_framebuffer_coords(rhi_defer_queue_t *q, uint32_t xstart, uint32_t ystart);
void rhi_defer_push_set_horizontal_display_range(rhi_defer_queue_t *q, uint16_t x1, uint16_t x2);
void rhi_defer_push_set_vertical_display_range(rhi_defer_queue_t *q, uint16_t y1, uint16_t y2);
void rhi_defer_push_set_display_mode(rhi_defer_queue_t *q, bool depth_24bpp, bool is_pal, bool is_480i, int width_mode);
void rhi_defer_push_load_image(rhi_defer_queue_t *q, uint16_t x, uint16_t y, uint16_t w, uint16_t h,
                               uint16_t *vram, bool mask_test, bool set_mask);
void rhi_defer_push_toggle_display(rhi_defer_queue_t *q, bool status);

/* ---- native 1x interpolants (spec 3.8 / 7: our encoding, shared with the clean-room shaders) */
unsigned rhi_triangle_anchor(const int32_t x[3]);
void rhi_triangle_interpolant(uint32_t plane[2], const int32_t x[3], const int32_t y[3],
                              const int32_t value[3], int64_t denom, unsigned anchor);
void rhi_pack_line_coverage(uint32_t coverage[2], const int32_t x[2], const int32_t y[2]);
bool rhi_line_color_planes(uint32_t planes[6], const int32_t x[2], const int32_t y[2],
                           const uint32_t colors[2]);
TTRect rhi_sampled_vram_rect(unsigned tex_x, unsigned tex_y,
                             unsigned min_u, unsigned min_v, unsigned max_u, unsigned max_v,
                             unsigned mask_x, unsigned mask_y, unsigned or_x, unsigned or_y,
                             unsigned shift);

/* ---- HD texture tracker: interface only; replacement textures are off in this build ----- */
typedef struct TTGpuImage TTGpuImage;   /* opaque: the Vulkan backend hands out Image* */
typedef struct TTStaging  TTStaging;    /* opaque: Buffer* */
typedef struct TextureTracker TextureTracker;
typedef struct TextureTrackerSaveState TextureTrackerSaveState;
typedef struct HdTextureHandle { int32_t index; uint32_t serial; } HdTextureHandle;
typedef struct HdTexture {
   TTGpuImage *texture;       /* +1 reference for the caller */
   TTRect vram_rect;
   TTRect texel_rect;
} HdTexture;
typedef struct LoadedLevel { int width, height; uint8_t *owned_data; } LoadedLevel;
typedef struct LoadedLevels { LoadedLevel levels[16]; int count; TTStaging *staging; } LoadedLevels;
typedef struct TTPageBlit {
   int dst_x, dst_y, dst_w, dst_h;
   int src_x, src_y, src_w, src_h;
   int full_res_levels;
} TTPageBlit;
typedef struct UsedMode { TextureMode mode; unsigned palette_offset_x, palette_offset_y; } UsedMode;
typedef struct TextureTrackerConfig {
   bool dump_enabled, hd_textures_enabled, eager_textures, lazy_sync;
   bool dump_mode_rect, dump_mode_pages, replacement_mode_pages, replacement_fallback;
   bool reduce_palette_range;
} TextureTrackerConfig;
typedef struct TTGpuBackend {
   void *ctx;
   TTGpuImage *(*upload_levels)(void *ctx, const LoadedLevels *levels);
   void (*image_addref)(void *ctx, TTGpuImage *img);
   void (*image_release)(void *ctx, TTGpuImage *img);
   unsigned (*image_width)(void *ctx, TTGpuImage *img);
   unsigned (*image_height)(void *ctx, TTGpuImage *img);
   size_t (*image_vram_bytes)(void *ctx, TTGpuImage *img);
   TTGpuImage *(*page_begin)(void *ctx, TTGpuImage *reuse, int width, int height, int mip_levels);
   void (*page_blit)(void *ctx, TTGpuImage *page, TTGpuImage *src, const TTPageBlit *b);
   void (*page_end)(void *ctx, TTGpuImage *page);
   TTStaging *(*staging_alloc)(void *ctx, int width, int height, int levels, uint8_t **level_data);
   void (*staging_release)(void *ctx, TTStaging *staging);
} TTGpuBackend;

static INLINE HdTextureHandle hd_handle_make_none(void) { HdTextureHandle h; h.index = -1; h.serial = 0; return h; }
static INLINE bool hd_handle_is_none(const HdTextureHandle *h) { return h->index < 0; }
static INLINE bool hd_handle_eq(const HdTextureHandle *a, const HdTextureHandle *b)
{ return a->index == b->index && a->serial == b->serial; }
static INLINE bool hd_handle_ne(const HdTextureHandle *a, const HdTextureHandle *b) { return !hd_handle_eq(a, b); }
static INLINE bool hd_handle_gt(const HdTextureHandle *a, const HdTextureHandle *b)
{ return a->index != b->index ? a->index > b->index : a->serial > b->serial; }

TextureTracker *texture_tracker_new(const TTGpuBackend *backend, void *user);
void texture_tracker_free(TextureTracker *t);
void texture_tracker_upload(TextureTracker *t, TTRect rect, uint16_t *vram);
void texture_tracker_set_cache_budgets(TextureTracker *t, size_t ram_bytes, size_t vram_bytes);
void texture_tracker_load_state(TextureTracker *t, const TextureTrackerSaveState *s);
void texture_tracker_save_state(TextureTracker *t, TextureTrackerSaveState *s);
void texture_tracker_clearRegion(TextureTracker *t, TTRect rect, uint16_t fill);
void texture_tracker_notifyReadback(TextureTracker *t, TTRect rect, uint16_t *vram);
void texture_tracker_endFrame(TextureTracker *t);
HdTextureHandle texture_tracker_get_hd_texture_index(TextureTracker *t, TTRect vram_rect, const UsedMode *mode,
                                                     unsigned texture_offset_x, unsigned texture_offset_y,
                                                     bool *fastpath_capable_out, bool *cache_hit_out);
HdTexture texture_tracker_get_hd_texture(TextureTracker *t, HdTextureHandle h);
void texture_tracker_blit(TextureTracker *t, TTRect dst, TTRect src);
void texture_tracker_on_queues_reset(TextureTracker *t);
bool texture_tracker_hd_textures_enabled(bool replace_textures);
void texture_tracker_set_texture_dir_mode(int mode);
void texture_tracker_reload_textures_from_disk(TextureTracker *t);
void texture_tracker_set_config(TextureTracker *t, const TextureTrackerConfig *cfg);
void texture_tracker_ensure_directories(TextureTracker *t, bool dump, bool replace);
TextureTrackerSaveState *tts_new(void);
void tts_free(TextureTrackerSaveState *s);

/* ---- HDR display transform / post (HDR is off: psx_hdr_active stays false) ----------- */
#define HDR_POST_CONV_MAX       6
#define HDR_DT_ACES2_CUBE       2
#define HDR_DT_ACES2_LUT_WIDTH  2
#define HDR_DT_FILM_LUT_WIDTH   2
#define HDR_DT_DESAT_WIDTH      2
#define HDR_DT_DESAT_HEIGHT     2
struct hdr_dt_block { float data[60]; float gm[4]; };
struct hdr_post_frame {
   int bloom;
   int levels;
   float bright[4];
   float hal_bloom[4];
   float band_w[2];
   float ca;
};
void hdr_dt_fill(struct hdr_dt_block *b, float paper_white, float max_nits, float min_nits,
                 const uint16_t *panel_xy);
unsigned hdr_dt_generation(void);
unsigned hdr_dt_serial(void);
const uint16_t *hdr_dt_aces2_cube(void);
const uint16_t *hdr_dt_aces2_lut(void);
const uint16_t *hdr_dt_film_lut(void);
const uint16_t *hdr_dt_film_desat(void);
uint16_t hdr_dt_unorm16_to_half(uint16_t v);
bool hdr_post_enabled(void);
bool hdr_post_compact(void);
void hdr_post_frame_params(struct hdr_post_frame *f, unsigned w, unsigned h);

/* ---- analog cable (off) --------------------------------------------------------------- */
void analog_trap_coeffs(double inv_ratio, double c[5]);

#ifdef __cplusplus
}
#endif
#endif /* PSX_RHI_SHIM_H */
