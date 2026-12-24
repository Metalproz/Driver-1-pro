/* rhi_shim.c - our own implementations behind the clean shim headers (driver_personal C198, Q89).
 *
 * Everything here is written from (a) how the vendored MIT rhi_lib_vulkan.c calls it, (b)
 * driver_personal/design/C198_BEETLE_SHADER_SPEC.md (sections 3.8, 6, 7), (c) the Khronos SPIR-V
 * specification (reflection) and (d) plain C library behaviour (crc32, files, strlcpy). No GPL
 * Beetle source (rhi_tt.c, rhi_defer.c, rhi_spirv_reflect.cpp, rhi_intf.c, ...) was consulted.
 * Licence: as the runtime (PolyForm Noncommercial 1.0.0). Host-only (M8). */
#include "rhi_shim.h"
#include "rhi_spirv_reflect.h"
#include <stdarg.h>
#include <compat/strl.h>
#include <encodings/crc32.h>
#include <file/file_path.h>
#include <streams/file_stream.h>
#include <sys/stat.h>
#include <errno.h>
#if defined(_WIN32)
#include <direct.h>
#include <io.h>
#endif

/* ===================================================================================== */
/* Globals the C file reads. Values = the P1 configuration of spec section 5.            */
/* ===================================================================================== */
bool     psx_hdr_active = false;
int      psx_hdr_scrgb = 0;
float    psx_hdr_paper_white_nits = 200.0f;
float    psx_hdr_black_pq = 0.0f;
float    psx_hdr_to_panel[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 };
float    psx_hdr_max_nits = 1000.0f;
int      psx_hdr_expand_gamut = 0;
int      psx_hdr_shoulder = 0;
int      psx_hdr_sdr_eotf = 0;
int      psx_src_primaries = 0;
int      psx_video_cable = 0;
uint16_t psx_hdr_panel_xy[8];
float    psx_phase_error = 0.0f;
int      psx_black_setup = 0;
int      psx_hdr_overbright_hot = 0;
unsigned int psx_pgxp_mode = 0;
int      psx_pgxp_color = 0;
int      psx_hdr_multipass = 0;
char     retro_save_directory[4096];   /* empty = no on-disk pipeline cache */

enum psx_internal_color_mode_e psx_internal_color_mode = PSX_INTERNAL_COLOR_32BPP;
enum dither_mode psx_gpu_dither_mode = DITHER_OFF;   /* user decision pending (spec 8 q3) */
int  filter_mode = 0;                               /* nearest: filters are not clean-room yet */
int  crop_overscan = 2;
bool widescreen_hack = false;
int  widescreen_hack_aspect_ratio_setting = 1;
int  aspect_ratio_setting = 0;
bool content_is_pal = false;
retro_environment_t environ_cb = NULL;
enum rhi_renderer_type rhi_type = RHI_VULKAN;

/* ===================================================================================== */
/* Logging                                                                               */
/* ===================================================================================== */
static int s_shim_verbose = -1;
static int shim_verbose(void)
{
   if (s_shim_verbose < 0)
      s_shim_verbose = getenv("PSX_BEETLE_VERBOSE") ? 1 : 0;
   return s_shim_verbose;
}
static void shim_vlog(enum retro_log_level level, const char *fmt, va_list ap)
{
   if (level < RETRO_LOG_WARN && !shim_verbose())
      return;
   fputs(level >= RETRO_LOG_ERROR ? "psxrecomp: beetle: error: " :
         level >= RETRO_LOG_WARN ? "psxrecomp: beetle: warning: " : "psxrecomp: beetle: ", stdout);
   vfprintf(stdout, fmt, ap);
}
static void RETRO_CALLCONV shim_log_cb(enum retro_log_level level, const char *fmt, ...)
{
   va_list ap;
   va_start(ap, fmt);
   shim_vlog(level, fmt, ap);
   va_end(ap);
}
retro_log_printf_t log_cb = shim_log_cb;

void rhi_shim_log(enum retro_log_level level, const char *fmt, ...)
{
   va_list ap;
   va_start(ap, fmt);
   shim_vlog(level, fmt, ap);
   va_end(ap);
}
void tt_log_startup(const char *fmt, ...)
{
   va_list ap;
   va_start(ap, fmt);
   fputs("psxrecomp: beetle: ", stdout);
   vfprintf(stdout, fmt, ap);
   va_end(ap);
}
void tt_frame_advance(void) {}

/* ===================================================================================== */
/* rhi_intf helpers                                                                      */
/* ===================================================================================== */
/* Our display adapter programs the horizontal range so the crop window IS the range
 * (gpu_vk_beetle.c): start = horiz_start, width = horiz_end - horiz_start. */
uint32_t rhi_common_crop_window(int crop, int32_t horiz_start, int32_t horiz_end)
{
   int32_t w = horiz_end - horiz_start;
   (void)crop;
   if (w < 0) w = 0;
   return ((uint32_t)horiz_start & 0xFFFFu) | (((uint32_t)w & 0xFFFFu) << 16);
}
float rhi_common_get_aspect_ratio(bool pal, int crop, int first_visible, int last_visible,
                                  int aspect_ratio, bool vram_override, bool widescreen, int widescreen_ar)
{
   (void)pal; (void)crop; (void)first_visible; (void)last_visible; (void)aspect_ratio;
   (void)vram_override; (void)widescreen; (void)widescreen_ar;
   return 4.0f / 3.0f;
}
double rhi_common_get_timing_fps(void) { return 59.94; }
unsigned GPU_get_display_change_count(void) { return 1; }

/* ===================================================================================== */
/* Deferred-op queue (ops arriving before context_reset)                                 */
/* ===================================================================================== */
static rhi_defer_op_t *defer_slot(rhi_defer_queue_t *q, rhi_defer_kind kind)
{
   if (q->count >= q->cap)
   {
      unsigned ncap = q->cap ? q->cap * 2 : 16;
      rhi_defer_op_t *n = (rhi_defer_op_t *)realloc(q->ops, ncap * sizeof(*n));
      if (!n)
         return NULL;
      q->ops = n;
      q->cap = ncap;
   }
   memset(&q->ops[q->count], 0, sizeof(q->ops[0]));
   q->ops[q->count].kind = kind;
   return &q->ops[q->count++];
}
unsigned rhi_defer_count(const rhi_defer_queue_t *q) { return q->count; }
void rhi_defer_clear(rhi_defer_queue_t *q)
{
   free(q->ops);
   q->ops = NULL;
   q->count = q->cap = 0;
}
void rhi_defer_drain(rhi_defer_queue_t *q, rhi_defer_dispatch_t fn, void *user)
{
   /* Detach first: a dispatched op may queue again (it should not, the renderer is up). */
   rhi_defer_queue_t local = *q;
   unsigned i;
   q->ops = NULL; q->count = q->cap = 0;
   for (i = 0; i < local.count; i++)
      fn(user, &local.ops[i]);
   free(local.ops);
}
void rhi_defer_push_set_tex_window(rhi_defer_queue_t *q, uint8_t tww, uint8_t twh, uint8_t twx, uint8_t twy)
{
   rhi_defer_op_t *o = defer_slot(q, RHI_DEFER_SET_TEX_WINDOW);
   if (o) { o->u.set_tex_window.tww = tww; o->u.set_tex_window.twh = twh;
            o->u.set_tex_window.twx = twx; o->u.set_tex_window.twy = twy; }
}
void rhi_defer_push_set_draw_offset(rhi_defer_queue_t *q, int16_t x, int16_t y)
{
   rhi_defer_op_t *o = defer_slot(q, RHI_DEFER_SET_DRAW_OFFSET);
   if (o) { o->u.set_draw_offset.x = x; o->u.set_draw_offset.y = y; }
}
void rhi_defer_push_set_draw_area(rhi_defer_queue_t *q, uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1)
{
   rhi_defer_op_t *o = defer_slot(q, RHI_DEFER_SET_DRAW_AREA);
   if (o) { o->u.set_draw_area.x0 = x0; o->u.set_draw_area.y0 = y0;
            o->u.set_draw_area.x1 = x1; o->u.set_draw_area.y1 = y1; }
}
void rhi_defer_push_set_vram_framebuffer_coords(rhi_defer_queue_t *q, uint32_t xstart, uint32_t ystart)
{
   rhi_defer_op_t *o = defer_slot(q, RHI_DEFER_SET_VRAM_FRAMEBUFFER_COORDS);
   if (o) { o->u.set_vram_framebuffer_coords.xstart = xstart; o->u.set_vram_framebuffer_coords.ystart = ystart; }
}
void rhi_defer_push_set_horizontal_display_range(rhi_defer_queue_t *q, uint16_t x1, uint16_t x2)
{
   rhi_defer_op_t *o = defer_slot(q, RHI_DEFER_SET_HORIZONTAL_DISPLAY_RANGE);
   if (o) { o->u.set_horizontal_display_range.x1 = x1; o->u.set_horizontal_display_range.x2 = x2; }
}
void rhi_defer_push_set_vertical_display_range(rhi_defer_queue_t *q, uint16_t y1, uint16_t y2)
{
   rhi_defer_op_t *o = defer_slot(q, RHI_DEFER_SET_VERTICAL_DISPLAY_RANGE);
   if (o) { o->u.set_vertical_display_range.y1 = y1; o->u.set_vertical_display_range.y2 = y2; }
}
void rhi_defer_push_set_display_mode(rhi_defer_queue_t *q, bool depth_24bpp, bool is_pal, bool is_480i, int width_mode)
{
   rhi_defer_op_t *o = defer_slot(q, RHI_DEFER_SET_DISPLAY_MODE);
   if (o) { o->u.set_display_mode.depth_24bpp = depth_24bpp; o->u.set_display_mode.is_pal = is_pal;
            o->u.set_display_mode.is_480i = is_480i; o->u.set_display_mode.width_mode = width_mode; }
}
void rhi_defer_push_load_image(rhi_defer_queue_t *q, uint16_t x, uint16_t y, uint16_t w, uint16_t h,
                               uint16_t *vram, bool mask_test, bool set_mask)
{
   rhi_defer_op_t *o = defer_slot(q, RHI_DEFER_LOAD_IMAGE);
   if (o) { o->u.load_image.x = x; o->u.load_image.y = y; o->u.load_image.w = w; o->u.load_image.h = h;
            o->u.load_image.vram = vram; o->u.load_image.mask_test = mask_test;
            o->u.load_image.set_mask = set_mask; }
}
void rhi_defer_push_toggle_display(rhi_defer_queue_t *q, bool status)
{
   rhi_defer_op_t *o = defer_slot(q, RHI_DEFER_TOGGLE_DISPLAY);
   if (o) o->u.toggle_display.status = status;
}

/* ===================================================================================== */
/* Native 1x interpolants: our encoding (spec 3.8 / 7, shared with shaders_rhi_cleanroom) */
/* ===================================================================================== */
/* PS1 core vertex: the leftmost vertex, the first one on equal X. Recorded only; the
 * clean-room shaders anchor at the provoking vertex (spec open question 1). */
unsigned rhi_triangle_anchor(const int32_t x[3])
{
   unsigned a = 0;
   if (x[1] < x[a]) a = 1;
   if (x[2] < x[a]) a = 2;
   return a;
}

/* Signed 64-bit division rounded to nearest, ties away from zero. */
static int64_t div_round(int64_t num, int64_t den)
{
   if (den < 0) { num = -num; den = -den; }
   if (num >= 0) return (num + den / 2) / den;
   return -((-num + den / 2) / den);
}

/* plane[0] = d(value)/dx, plane[1] = d(value)/dy, both in 12-bit fixed point. The value
 * at pixel P is (V0 << 12) + plane[0] * (Px - X0) + plane[1] * (Py - Y0), >> 12, with
 * (X0, Y0, V0) the provoking vertex (the shader side). denom is the C file's
 * (x1-x0)(y2-y1) - (x2-x1)(y1-y0). */
void rhi_triangle_interpolant(uint32_t plane[2], const int32_t x[3], const int32_t y[3],
                              const int32_t value[3], int64_t denom, unsigned anchor)
{
   int64_t dv10 = (int64_t)value[1] - value[0], dv21 = (int64_t)value[2] - value[1];
   int64_t num_x = dv10 * ((int64_t)y[2] - y[1]) - dv21 * ((int64_t)y[1] - y[0]);
   int64_t num_y = ((int64_t)x[1] - x[0]) * dv21 - ((int64_t)x[2] - x[1]) * dv10;
   (void)anchor;
   if (!denom) { plane[0] = plane[1] = 0; return; }
   plane[0] = (uint32_t)(int32_t)div_round(num_x * 4096, denom);
   plane[1] = (uint32_t)(int32_t)div_round(num_y * 4096, denom);
}

void rhi_pack_line_coverage(uint32_t coverage[2], const int32_t x[2], const int32_t y[2])
{
   coverage[0] = (uint32_t)(uint16_t)x[0] | ((uint32_t)(uint16_t)y[0] << 16);
   coverage[1] = (uint32_t)(uint16_t)(x[1] - x[0]) | ((uint32_t)(uint16_t)(y[1] - y[0]) << 16);
}

/* Native colour planes need 16bpp internal colour (P2); we run 32bpp, so never. */
bool rhi_line_color_planes(uint32_t planes[6], const int32_t x[2], const int32_t y[2],
                           const uint32_t colors[2])
{
   (void)planes; (void)x; (void)y; (void)colors;
   return false;
}

/* Halfword range [lo, hi] a texture axis can reach: through the window ((c & mask) | or)
 * the value stays within [or, or | mask]; without a window, within the UV limits. */
static void axis_range(unsigned minc, unsigned maxc, unsigned mask, unsigned orv,
                       unsigned *lo, unsigned *hi)
{
   if ((mask & 0xFFu) != 0xFFu)
   {
      *lo = orv & 0xFFu;
      *hi = (orv | mask) & 0xFFu;
      if (*hi < *lo) *hi = *lo;
   }
   else if (maxc > 255 || minc > maxc)
   {
      *lo = 0;
      *hi = 255;
   }
   else
   {
      *lo = minc;
      *hi = maxc;
   }
}
TTRect rhi_sampled_vram_rect(unsigned tex_x, unsigned tex_y,
                             unsigned min_u, unsigned min_v, unsigned max_u, unsigned max_v,
                             unsigned mask_x, unsigned mask_y, unsigned or_x, unsigned or_y,
                             unsigned shift)
{
   TTRect r;
   unsigned ulo, uhi, vlo, vhi;
   axis_range(min_u, max_u, mask_x, or_x, &ulo, &uhi);
   axis_range(min_v, max_v, mask_y, or_y, &vlo, &vhi);
   r.x = tex_x + (ulo >> shift);
   r.width = (uhi >> shift) - (ulo >> shift) + 1;
   r.y = tex_y + vlo;
   r.height = vhi - vlo + 1;
   /* A page running past the VRAM edge wraps: be conservative and take the whole axis. */
   if (r.x >= FB_WIDTH || r.x + r.width > FB_WIDTH) { r.x = 0; r.width = FB_WIDTH; }
   if (r.y >= FB_HEIGHT || r.y + r.height > FB_HEIGHT) { r.y = 0; r.height = FB_HEIGHT; }
   return r;
}

/* ===================================================================================== */
/* HD texture tracker: replacement textures are off here. The only live duty is the       */
/* binding-4 dummy (spec 7: a valid image for the 'none' handle on every textured batch). */
/* ===================================================================================== */
struct TextureTracker
{
   TTGpuBackend vt;
   TTGpuImage *dummy;       /* 1x1 RGBA8, our +1 */
   uint8_t dummy_px[4];
};
struct TextureTrackerSaveState { int unused; };

TextureTracker *texture_tracker_new(const TTGpuBackend *backend, void *user)
{
   TextureTracker *t = (TextureTracker *)calloc(1, sizeof(*t));
   (void)user;
   if (!t)
      return NULL;
   if (backend)
      t->vt = *backend;
   return t;
}
static TTGpuImage *tt_dummy(TextureTracker *t)
{
   if (!t->dummy && t->vt.upload_levels)
   {
      LoadedLevels lv;
      memset(&lv, 0, sizeof(lv));
      memset(t->dummy_px, 0, sizeof(t->dummy_px));
      lv.count = 1;
      lv.levels[0].width = 1;
      lv.levels[0].height = 1;
      lv.levels[0].owned_data = t->dummy_px;
      t->dummy = t->vt.upload_levels(t->vt.ctx, &lv);
   }
   return t->dummy;
}
void texture_tracker_free(TextureTracker *t)
{
   if (!t)
      return;
   if (t->dummy && t->vt.image_release)
      t->vt.image_release(t->vt.ctx, t->dummy);
   free(t);
}
HdTexture texture_tracker_get_hd_texture(TextureTracker *t, HdTextureHandle h)
{
   HdTexture hd;
   (void)h;
   memset(&hd, 0, sizeof(hd));
   if (t)
   {
      hd.texture = tt_dummy(t);
      if (hd.texture && t->vt.image_addref)
         t->vt.image_addref(t->vt.ctx, hd.texture);   /* the caller releases its +1 */
   }
   return hd;
}
HdTextureHandle texture_tracker_get_hd_texture_index(TextureTracker *t, TTRect vram_rect, const UsedMode *mode,
                                                     unsigned texture_offset_x, unsigned texture_offset_y,
                                                     bool *fastpath_capable_out, bool *cache_hit_out)
{
   (void)t; (void)vram_rect; (void)mode; (void)texture_offset_x; (void)texture_offset_y;
   if (fastpath_capable_out) *fastpath_capable_out = false;
   if (cache_hit_out) *cache_hit_out = false;
   return hd_handle_make_none();
}
void texture_tracker_upload(TextureTracker *t, TTRect rect, uint16_t *vram) { (void)t; (void)rect; (void)vram; }
void texture_tracker_set_cache_budgets(TextureTracker *t, size_t ram_bytes, size_t vram_bytes)
{ (void)t; (void)ram_bytes; (void)vram_bytes; }
void texture_tracker_load_state(TextureTracker *t, const TextureTrackerSaveState *s) { (void)t; (void)s; }
void texture_tracker_save_state(TextureTracker *t, TextureTrackerSaveState *s) { (void)t; (void)s; }
void texture_tracker_clearRegion(TextureTracker *t, TTRect rect, uint16_t fill) { (void)t; (void)rect; (void)fill; }
void texture_tracker_notifyReadback(TextureTracker *t, TTRect rect, uint16_t *vram) { (void)t; (void)rect; (void)vram; }
void texture_tracker_endFrame(TextureTracker *t) { (void)t; }
void texture_tracker_blit(TextureTracker *t, TTRect dst, TTRect src) { (void)t; (void)dst; (void)src; }
void texture_tracker_on_queues_reset(TextureTracker *t) { (void)t; }
bool texture_tracker_hd_textures_enabled(bool replace_textures) { (void)replace_textures; return false; }
void texture_tracker_set_texture_dir_mode(int mode) { (void)mode; }
void texture_tracker_reload_textures_from_disk(TextureTracker *t) { (void)t; }
void texture_tracker_set_config(TextureTracker *t, const TextureTrackerConfig *cfg) { (void)t; (void)cfg; }
void texture_tracker_ensure_directories(TextureTracker *t, bool dump, bool replace) { (void)t; (void)dump; (void)replace; }
TextureTrackerSaveState *tts_new(void) { return (TextureTrackerSaveState *)calloc(1, sizeof(TextureTrackerSaveState)); }
void tts_free(TextureTrackerSaveState *s) { free(s); }

/* ===================================================================================== */
/* HDR / analog: off (psx_hdr_active = false, psx_video_cable = 0). Inert answers.        */
/* ===================================================================================== */
void hdr_dt_fill(struct hdr_dt_block *b, float paper_white, float max_nits, float min_nits,
                 const uint16_t *panel_xy)
{
   (void)paper_white; (void)max_nits; (void)min_nits; (void)panel_xy;
   if (b) memset(b, 0, sizeof(*b));
}
unsigned hdr_dt_generation(void) { return 0; }
unsigned hdr_dt_serial(void) { return 0; }
const uint16_t *hdr_dt_aces2_cube(void) { return NULL; }
const uint16_t *hdr_dt_aces2_lut(void) { return NULL; }
const uint16_t *hdr_dt_film_lut(void) { return NULL; }
const uint16_t *hdr_dt_film_desat(void) { return NULL; }
uint16_t hdr_dt_unorm16_to_half(uint16_t v) { (void)v; return 0; }
bool hdr_post_enabled(void) { return false; }
bool hdr_post_compact(void) { return true; }
void hdr_post_frame_params(struct hdr_post_frame *f, unsigned w, unsigned h)
{
   (void)w; (void)h;
   if (f) memset(f, 0, sizeof(*f));
}
void analog_trap_coeffs(double inv_ratio, double c[5])
{
   (void)inv_ratio;
   c[0] = 1.0; c[1] = c[2] = c[3] = c[4] = 0.0;
}

/* ===================================================================================== */
/* SPIR-V reflection (from the Khronos SPIR-V specification, unified, sections 2.3/3)     */
/* ===================================================================================== */
enum {
   SPV_MAGIC = 0x07230203u,
   OP_ENTRY_POINT = 15, OP_TYPE_BOOL = 20, OP_TYPE_INT = 21, OP_TYPE_FLOAT = 22,
   OP_TYPE_VECTOR = 23, OP_TYPE_MATRIX = 24, OP_TYPE_IMAGE = 25, OP_TYPE_SAMPLER = 26,
   OP_TYPE_SAMPLED_IMAGE = 27, OP_TYPE_ARRAY = 28, OP_TYPE_RUNTIME_ARRAY = 29,
   OP_TYPE_STRUCT = 30, OP_TYPE_POINTER = 32, OP_CONSTANT = 43,
   OP_SPEC_CONSTANT_TRUE = 48, OP_SPEC_CONSTANT_FALSE = 49, OP_SPEC_CONSTANT = 50,
   OP_VARIABLE = 59, OP_DECORATE = 71, OP_MEMBER_DECORATE = 72,
   DEC_SPEC_ID = 1, DEC_BLOCK = 2, DEC_BUFFER_BLOCK = 3, DEC_ARRAY_STRIDE = 6, DEC_MATRIX_STRIDE = 7,
   DEC_BUILTIN = 11, DEC_LOCATION = 30, DEC_BINDING = 33, DEC_DESCRIPTOR_SET = 34, DEC_OFFSET = 35,
   SC_UNIFORM_CONSTANT = 0, SC_INPUT = 1, SC_UNIFORM = 2, SC_OUTPUT = 3, SC_PUSH_CONSTANT = 9,
   SC_STORAGE_BUFFER = 12,
   DIM_BUFFER = 5, DIM_SUBPASS_DATA = 6,
   EXEC_VERTEX = 0, EXEC_FRAGMENT = 4
};

typedef struct SpvId
{
   uint16_t op;              /* defining opcode (types / variables / constants) */
   uint32_t a, b, c;         /* operands kept per opcode (see the parse loop) */
   uint32_t image_sampled;   /* OpTypeImage: Sampled operand */
   uint32_t location, binding, set, spec_id, array_stride;
   uint8_t has_location, has_binding, has_set, has_spec_id, builtin, block, buffer_block;
   uint32_t member_first;    /* struct: index into the member table */
   uint32_t member_count;
} SpvId;

typedef struct SpvMember { uint32_t offset; uint8_t has_offset; uint32_t type; } SpvMember;

static uint32_t spv_type_size(const SpvId *ids, uint32_t bound, const SpvMember *mem, uint32_t type, int depth);

static uint32_t spv_const_value(const SpvId *ids, uint32_t bound, uint32_t id)
{
   if (id < bound && ids[id].op == OP_CONSTANT)
      return ids[id].c;
   return 1;
}

static uint32_t spv_type_size(const SpvId *ids, uint32_t bound, const SpvMember *mem, uint32_t type, int depth)
{
   const SpvId *t;
   if (type >= bound || depth > 16)
      return 0;
   t = &ids[type];
   switch (t->op)
   {
   case OP_TYPE_BOOL:  return 4;
   case OP_TYPE_INT:
   case OP_TYPE_FLOAT: return t->a / 8;                                            /* width */
   case OP_TYPE_VECTOR: return t->b * spv_type_size(ids, bound, mem, t->a, depth + 1);  /* count * comp */
   case OP_TYPE_MATRIX: return t->b * spv_type_size(ids, bound, mem, t->a, depth + 1);  /* cols * column */
   case OP_TYPE_ARRAY:
   {
      uint32_t n = spv_const_value(ids, bound, t->b);
      uint32_t stride = t->array_stride ? t->array_stride : spv_type_size(ids, bound, mem, t->a, depth + 1);
      return n * stride;
   }
   case OP_TYPE_STRUCT:
   {
      uint32_t i, end = 0, off = 0;
      for (i = 0; i < t->member_count; i++)
      {
         const SpvMember *m = &mem[t->member_first + i];
         uint32_t sz = spv_type_size(ids, bound, mem, m->type, depth + 1);
         off = m->has_offset ? m->offset : end;
         if (off + sz > end)
            end = off + sz;
      }
      return end;
   }
   default:
      return 0;
   }
}

int rhi_spirv_reflect(const uint32_t *words, size_t count, RhiSpirvResourceLayout *out)
{
   SpvId *ids = NULL;
   SpvMember *mem = NULL;
   uint32_t bound, mem_count = 0, mem_cap = 0;
   uint32_t exec_model = 0xFFFFFFFFu;
   size_t pos;
   int ok = 0;

   memset(out, 0, sizeof(*out));
   if (!words || count < 5 || words[0] != SPV_MAGIC)
      return 0;
   bound = words[3];
   if (!bound || bound > (1u << 22))
      return 0;
   ids = (SpvId *)calloc(bound, sizeof(SpvId));
   if (!ids)
      return 0;

   /* Pass 1: types, constants, variables, decorations. */
   for (pos = 5; pos < count; )
   {
      uint32_t wc = words[pos] >> 16, op = words[pos] & 0xFFFFu;
      const uint32_t *w = words + pos;
      if (!wc || pos + wc > count)
         goto done;
      switch (op)
      {
      case OP_ENTRY_POINT:
         if (wc >= 2 && exec_model == 0xFFFFFFFFu) exec_model = w[1];
         break;
      case OP_TYPE_BOOL:
         if (wc >= 2 && w[1] < bound) ids[w[1]].op = (uint16_t)op;
         break;
      case OP_TYPE_INT: case OP_TYPE_FLOAT: case OP_TYPE_VECTOR: case OP_TYPE_MATRIX:
      case OP_TYPE_SAMPLED_IMAGE: case OP_TYPE_ARRAY: case OP_TYPE_RUNTIME_ARRAY: case OP_TYPE_SAMPLER:
         if (wc >= 2 && w[1] < bound)
         {
            ids[w[1]].op = (uint16_t)op;
            if (wc >= 3) ids[w[1]].a = w[2];
            if (wc >= 4) ids[w[1]].b = w[3];
         }
         break;
      case OP_TYPE_IMAGE:      /* result, sampled type, Dim, Depth, Arrayed, MS, Sampled, Format */
         if (wc >= 8 && w[1] < bound)
         {
            ids[w[1]].op = (uint16_t)op;
            ids[w[1]].a = w[2];
            ids[w[1]].b = w[3];
            ids[w[1]].image_sampled = w[7];
         }
         break;
      case OP_TYPE_STRUCT:
         if (wc >= 2 && w[1] < bound)
         {
            uint32_t n = wc - 2, i;
            if (mem_count + n > mem_cap)
            {
               uint32_t ncap = mem_cap ? mem_cap * 2 : 64;
               SpvMember *nm;
               while (ncap < mem_count + n) ncap *= 2;
               nm = (SpvMember *)realloc(mem, ncap * sizeof(SpvMember));
               if (!nm) goto done;
               memset(nm + mem_cap, 0, (ncap - mem_cap) * sizeof(SpvMember));
               mem = nm; mem_cap = ncap;
            }
            ids[w[1]].op = (uint16_t)op;
            ids[w[1]].member_first = mem_count;
            ids[w[1]].member_count = n;
            for (i = 0; i < n; i++)
               mem[mem_count + i].type = w[2 + i];
            mem_count += n;
         }
         break;
      case OP_TYPE_POINTER:    /* result, storage class, type */
         if (wc >= 4 && w[1] < bound)
         {
            ids[w[1]].op = (uint16_t)op;
            ids[w[1]].a = w[2];
            ids[w[1]].b = w[3];
         }
         break;
      case OP_CONSTANT:        /* result type, result, value */
         if (wc >= 4 && w[2] < bound)
         {
            ids[w[2]].op = (uint16_t)op;
            ids[w[2]].c = w[3];
         }
         break;
      case OP_SPEC_CONSTANT_TRUE: case OP_SPEC_CONSTANT_FALSE: case OP_SPEC_CONSTANT:
         if (wc >= 3 && w[2] < bound)
            ids[w[2]].op = (uint16_t)op;
         break;
      case OP_VARIABLE:        /* result type, result, storage class */
         if (wc >= 4 && w[2] < bound)
         {
            ids[w[2]].op = (uint16_t)op;
            ids[w[2]].a = w[1];
            ids[w[2]].b = w[3];
         }
         break;
      case OP_DECORATE:        /* target, decoration, literals */
         if (wc >= 3 && w[1] < bound)
         {
            SpvId *t = &ids[w[1]];
            uint32_t lit = wc >= 4 ? w[3] : 0;
            switch (w[2])
            {
            case DEC_SPEC_ID: t->spec_id = lit; t->has_spec_id = 1; break;
            case DEC_BLOCK: t->block = 1; break;
            case DEC_BUFFER_BLOCK: t->buffer_block = 1; break;
            case DEC_ARRAY_STRIDE: t->array_stride = lit; break;
            case DEC_BUILTIN: t->builtin = 1; break;
            case DEC_LOCATION: t->location = lit; t->has_location = 1; break;
            case DEC_BINDING: t->binding = lit; t->has_binding = 1; break;
            case DEC_DESCRIPTOR_SET: t->set = lit; t->has_set = 1; break;
            default: break;
            }
         }
         break;
      default:
         break;
      }
      pos += wc;
   }

   /* Member offsets need the struct member table, which pass 1 built. */
   for (pos = 5; pos < count; )
   {
      uint32_t wc = words[pos] >> 16, op = words[pos] & 0xFFFFu;
      const uint32_t *w = words + pos;
      if (op == OP_MEMBER_DECORATE && wc >= 5 && w[1] < bound && w[3] == DEC_OFFSET)
      {
         const SpvId *s = &ids[w[1]];
         if (s->op == OP_TYPE_STRUCT && w[2] < s->member_count)
         {
            mem[s->member_first + w[2]].offset = w[4];
            mem[s->member_first + w[2]].has_offset = 1;
         }
      }
      pos += wc;
   }

   /* Pass 2: classify. */
   {
      uint32_t id;
      for (id = 1; id < bound; id++)
      {
         const SpvId *v = &ids[id];
         if ((v->op == OP_SPEC_CONSTANT_TRUE || v->op == OP_SPEC_CONSTANT_FALSE || v->op == OP_SPEC_CONSTANT) &&
             v->has_spec_id && v->spec_id < RHI_SPIRV_NUM_SPEC_CONSTANTS)
            out->spec_constant_mask |= 1u << v->spec_id;
      }
      for (id = 1; id < bound; id++)
      {
         const SpvId *v = &ids[id], *ptr, *ty;
         uint32_t sc, ty_id;
         if (v->op != OP_VARIABLE)
            continue;
         sc = v->b;
         if (v->a >= bound || ids[v->a].op != OP_TYPE_POINTER)
            continue;
         ptr = &ids[v->a];
         ty_id = ptr->b;
         if (ty_id >= bound)
            continue;
         ty = &ids[ty_id];

         if (sc == SC_INPUT || sc == SC_OUTPUT)
         {
            if (v->builtin || !v->has_location || v->location >= 32)
               continue;
            if (sc == SC_INPUT && exec_model == EXEC_VERTEX)
               out->input_mask |= 1u << v->location;
            else if (sc == SC_OUTPUT && exec_model == EXEC_FRAGMENT)
               out->output_mask |= 1u << v->location;
            continue;
         }
         if (sc == SC_PUSH_CONSTANT)
         {
            uint32_t sz = spv_type_size(ids, bound, mem, ty_id, 0);
            if (sz > out->push_constant_size)
               out->push_constant_size = sz;
            continue;
         }
         if (!v->has_binding)
            continue;
         {
            uint32_t set = v->has_set ? v->set : 0, bit;
            RhiSpirvSetLayout *L;
            if (set >= RHI_SPIRV_NUM_SETS || v->binding >= RHI_SPIRV_NUM_BINDINGS)
               continue;
            L = &out->sets[set];
            bit = 1u << v->binding;
            /* arrays of resources: classify the element */
            while ((ty->op == OP_TYPE_ARRAY || ty->op == OP_TYPE_RUNTIME_ARRAY) && ty->a < bound)
               ty = &ids[ty->a];

            if (sc == SC_UNIFORM_CONSTANT)
            {
               if (ty->op == OP_TYPE_SAMPLED_IMAGE && ty->a < bound)
               {
                  const SpvId *img = &ids[ty->a];
                  int fp = img->a < bound && ids[img->a].op == OP_TYPE_FLOAT;
                  if (img->b == DIM_BUFFER)
                     L->sampled_buffer_mask |= bit;
                  else
                  {
                     L->sampled_image_mask |= bit;
                     if (fp) L->fp_mask |= bit;
                  }
               }
               else if (ty->op == OP_TYPE_IMAGE)
               {
                  int fp = ty->a < bound && ids[ty->a].op == OP_TYPE_FLOAT;
                  if (ty->b == DIM_SUBPASS_DATA)
                  {
                     L->input_attachment_mask |= bit;
                     if (fp) L->fp_mask |= bit;
                  }
                  else if (ty->b == DIM_BUFFER)
                  {
                     if (ty->image_sampled == 2)
                        L->storage_buffer_mask |= bit;   /* storage texel buffer: not used by the shaders */
                     else
                        L->sampled_buffer_mask |= bit;
                  }
                  else if (ty->image_sampled == 2)
                  {
                     L->storage_image_mask |= bit;
                     if (fp) L->fp_mask |= bit;
                  }
                  else
                  {
                     L->separate_image_mask |= bit;
                     if (fp) L->fp_mask |= bit;
                  }
               }
               else if (ty->op == OP_TYPE_SAMPLER)
                  L->sampler_mask |= bit;
            }
            else if (sc == SC_UNIFORM)
            {
               if (ty->buffer_block)
                  L->storage_buffer_mask |= bit;
               else
                  L->uniform_buffer_mask |= bit;
            }
            else if (sc == SC_STORAGE_BUFFER)
               L->storage_buffer_mask |= bit;
         }
      }
   }
   ok = 1;
done:
   if (!ok)
      memset(out, 0, sizeof(*out));
   free(mem);
   free(ids);
   return ok;
}

/* ===================================================================================== */
/* The few libretro-common helpers the C file links against (our own, plain C)           */
/* ===================================================================================== */
uint32_t encoding_crc32(uint32_t crc, const uint8_t *buf, size_t len)
{
   /* CRC-32 (IEEE 802.3, reflected polynomial 0xEDB88320), zlib-compatible chaining. */
   static uint32_t table[256];
   static int ready;
   size_t i;
   if (!ready)
   {
      uint32_t n, k, c;
      for (n = 0; n < 256; n++)
      {
         c = n;
         for (k = 0; k < 8; k++)
            c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
         table[n] = c;
      }
      ready = 1;
   }
   crc = ~crc;
   for (i = 0; i < len; i++)
      crc = table[(crc ^ buf[i]) & 0xFFu] ^ (crc >> 8);
   return ~crc;
}

size_t strlcpy_retro__(char *s, const char *source, size_t len)
{
   size_t n = strlen(source);
   if (len)
   {
      size_t c = n < len - 1 ? n : len - 1;
      memcpy(s, source, c);
      s[c] = '\0';
   }
   return n;
}
size_t strlcat_retro__(char *s, const char *source, size_t len)
{
   size_t d = strnlen(s, len);
   if (d == len)
      return len + strlen(source);
   return d + strlcpy_retro__(s + d, source, len - d);
}

size_t fill_pathname_join(char *s, const char *dir, const char *path, size_t len)
{
   size_t n;
   if (!len) return 0;
   if (s != dir)
      strlcpy_retro__(s, dir ? dir : "", len);
   n = strlen(s);
   if (n && s[n - 1] != '/' && s[n - 1] != '\\' && n + 1 < len)
   {
      s[n++] = '/';
      s[n] = '\0';
   }
   return strlcat_retro__(s, path ? path : "", len);
}

bool path_is_valid(const char *path)
{
   struct stat st;
   return path && stat(path, &st) == 0;
}

bool path_mkdir(const char *dir)
{
   char buf[PATH_MAX_LENGTH];
   size_t i, n;
   if (!dir || !*dir)
      return false;
   strlcpy_retro__(buf, dir, sizeof(buf));
   n = strlen(buf);
   for (i = 1; i <= n; i++)
   {
      if (buf[i] == '/' || buf[i] == '\\' || buf[i] == '\0')
      {
         char keep = buf[i];
         buf[i] = '\0';
         if (!path_is_valid(buf))
         {
#if defined(_WIN32)
            if (_mkdir(buf) != 0 && errno != EEXIST) return false;
#else
            if (mkdir(buf, 0755) != 0 && errno != EEXIST) return false;
#endif
         }
         buf[i] = keep;
      }
   }
   return true;
}

/* Returns 1 and a NUL-terminated malloc'd buffer on success, 0 otherwise. */
int64_t filestream_read_file(const char *path, void **buf, int64_t *len)
{
   FILE *f;
   long size;
   uint8_t *data;
   if (buf) *buf = NULL;
   if (len) *len = 0;
   if (!path || !buf)
      return 0;
   f = fopen(path, "rb");
   if (!f)
      return 0;
   if (fseek(f, 0, SEEK_END) != 0 || (size = ftell(f)) < 0 || fseek(f, 0, SEEK_SET) != 0)
   {
      fclose(f);
      return 0;
   }
   data = (uint8_t *)malloc((size_t)size + 1);
   if (!data || fread(data, 1, (size_t)size, f) != (size_t)size)
   {
      free(data);
      fclose(f);
      return 0;
   }
   fclose(f);
   data[size] = 0;
   *buf = data;
   if (len) *len = size;
   return 1;
}

bool filestream_write_file_atomic(const char *path, const void *data, int64_t size)
{
   char tmp[PATH_MAX_LENGTH];
   FILE *f;
   if (!path || (!data && size))
      return false;
   snprintf(tmp, sizeof(tmp), "%s.tmp", path);
   f = fopen(tmp, "wb");
   if (!f)
      return false;
   if (size && fwrite(data, 1, (size_t)size, f) != (size_t)size)
   {
      fclose(f);
      remove(tmp);
      return false;
   }
   fclose(f);
   remove(path);
   if (rename(tmp, path) != 0)
   {
      remove(tmp);
      return false;
   }
   return true;
}
