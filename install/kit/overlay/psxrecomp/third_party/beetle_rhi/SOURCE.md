# beetle_rhi: vendored MIT parts of Beetle PSX HW's Vulkan renderer (driver_personal C198, Q87 / Q89)

- Source: official repository https://github.com/libretro/beetle-psx-libretro, commit
  `71ee81e77acd49296ecf4a683f5a61568ba80bf9` (2026-11-01, "gl: resolve only the tiles a frame wrote").
- Files taken unchanged, licence headers kept:
  - `rhi_lib_vulkan.c` (rhi/, `SPDX-License-Identifier: MIT`; folds in parallel-psx (ISC, see
    `COPYING.parallel-psx-ISC`) and volk (MIT, noted in the file)).
  - `rhi_upscaler.c`, `rhi_upscaler.h` (rhi/, `SPDX-License-Identifier: MIT`).
  - `libretro-common/include/...` headers (MIT, full licence text in each file; the fork's own copies of
    `libretro.h` / `libretro_vulkan.h`, which carry the upscaler interface the renderer uses).
- MIT licence (applies to the SPDX-MIT files above; copyright: the beetle-psx-libretro rhi authors):

  Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated
  documentation files (the "Software"), to deal in the Software without restriction, including without limitation the
  rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit
  persons to whom the Software is furnished to do so, subject to the following conditions: The above copyright notice
  and this permission notice shall be included in all copies or substantial portions of the Software. THE SOFTWARE IS
  PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
  MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT
  HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE,
  ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

- **Deliberately NOT taken** (no licence header = the repository's GPL-2 COPYING): `rhi/shaders_vulkan/**` (GLSL and
  the prebuilt SPIR-V `.inc` arrays the C file includes), `rhi_lib_vulkan.h`, `rhi_intf.*`, `rhi_defer.*`, `rhi_tt.*`,
  `tt_trace.*`, `rhi_interpolation.h`, `rhi_spirv_reflect.*`, `rhi_coherence.h`, `hdr_*`, `analog_trap.h`,
  `beetle_psx_globals.h`, `libretro_cbs.h`, `libretro_options.h`, everything under `mednafen/`.
  Our replacements: a clean shim (headers declaring only what the C file uses) and clean-room shaders written by a
  separate agent from `driver_personal/design/C198_BEETLE_SHADER_SPEC.md` (Q89; procedure in NOTES C198).
- Built (C198, Infrastructure #21, 04.11.) into the runtime as the 'Vulkan (Beetle)' variant of the Mods option 'GPU
  renderer (enhanced)' (runtime.cmake, only with the Vulkan SDK): `rhi_lib_vulkan.c` and `rhi_upscaler.c` compile
  unchanged against our clean shim `psxrecomp/runtime/beetle_shim/` (headers written from the C file's use sites + the
  spec; own SPIR-V reflection from the Khronos spec) and the clean-room shaders `psxrecomp/runtime/shaders_rhi_cleanroom/`
  (compiled at build time into `<build>/psx-runtime_beetle_shaders/shaders_vulkan/prebuilt/*.inc`). Frontend side
  (libretro HW-render handshake, Vulkan interface, options, gr_* adapter): `psxrecomp/runtime/src/gpu_vk_beetle.c`.
