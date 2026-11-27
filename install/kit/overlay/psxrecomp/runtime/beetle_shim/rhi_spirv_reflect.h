/* rhi_spirv_reflect.h - our own minimal SPIR-V reflection for the vendored rhi_lib_vulkan.c
 * (driver_personal C198, Q89). Written from the Khronos SPIR-V specification and the use site in
 * rhi_lib_vulkan.c (shader_init); the layout mirrors the C file's ResourceLayout field for field
 * (it static-asserts the size). Contract with the clean-room shaders: shaders_rhi_cleanroom/README.md. */
#ifndef PSX_RHI_SPIRV_REFLECT_H
#define PSX_RHI_SPIRV_REFLECT_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define RHI_SPIRV_NUM_SETS 4
#define RHI_SPIRV_NUM_BINDINGS 16
#define RHI_SPIRV_NUM_SPEC_CONSTANTS 13
typedef struct RhiSpirvSetLayout {
   uint32_t sampled_image_mask;     /* combined image samplers */
   uint32_t storage_image_mask;
   uint32_t uniform_buffer_mask;
   uint32_t storage_buffer_mask;
   uint32_t sampled_buffer_mask;    /* uniform texel buffers */
   uint32_t input_attachment_mask;
   uint32_t sampler_mask;
   uint32_t separate_image_mask;
   uint32_t fp_mask;                /* float-typed images */
   uint32_t immutable_sampler_mask; /* never set */
   uint64_t immutable_samplers;     /* never set */
} RhiSpirvSetLayout;
typedef struct RhiSpirvResourceLayout {
   uint32_t input_mask;          /* vertex input locations */
   uint32_t output_mask;         /* fragment output locations */
   uint32_t push_constant_size;  /* bytes, range starts at 0 */
   uint32_t spec_constant_mask;  /* constant_id bits, ids < 13 */
   RhiSpirvSetLayout sets[RHI_SPIRV_NUM_SETS];
} RhiSpirvResourceLayout;
/* Returns 1 on success; on malformed input the layout is left zeroed and 0 is returned. */
int rhi_spirv_reflect(const uint32_t *words, size_t count, RhiSpirvResourceLayout *out);
#ifdef __cplusplus
}
#endif
#endif
