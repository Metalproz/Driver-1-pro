#!/usr/bin/env python3
# Clean-room implementation from C198_BEETLE_SHADER_SPEC.md; not derived from Beetle PSX shader sources.
"""Build the clean-room shader set for the vendored rhi_lib_vulkan.c (C198, Q89).

For each of the 92 modules the C file includes as "shaders_vulkan/prebuilt/<module>.inc":
  - compile <module> from this folder if it exists, else the stage stub from stubs/ (spec 2.1 stub rule);
  - glslc --target-env=vulkan1.0 (SPIR-V 1.0, spec 1.2), warnings are errors;
  - spirv-val --target-env vulkan1.0;
  - write <out>/shaders_vulkan/prebuilt/<module>.inc = braced uint32 initializer list (the form the C file
    expects after `static const uint32_t ident[] =`), plus <out>/spv/<module>.spv.
Add <out> to the shim's include path so `#include "shaders_vulkan/prebuilt/x.inc"` resolves.

Usage: python build_shaders.py [--out DIR] [--reflect] [--only MODULE ...]
  --out      output folder (default: ./build, git-ignored)
  --reflect  also write <out>/reflect_summary.txt (spirv-cross --reflect per real module)
Tools: env VULKAN_SDK_BIN or C:/VulkanSDK/1.4.363.0/Bin (glslc, spirv-val, spirv-cross).
"""
import argparse
import hashlib
import json
import os
import struct
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
SDK_BIN = os.environ.get("VULKAN_SDK_BIN", r"C:/VulkanSDK/1.4.363.0/Bin")
EXE = ".exe" if os.name == "nt" else ""
GLSLC = os.path.join(SDK_BIN, "glslc" + EXE)
SPIRV_VAL = os.path.join(SDK_BIN, "spirv-val" + EXE)
SPIRV_CROSS = os.path.join(SDK_BIN, "spirv-cross" + EXE)

# All 92 modules, in the order rhi_lib_vulkan.c includes them (spec 2).
MODULES = """
quad.vert upscaler_motion.vert upscaler_motion.frag scaled.quad.frag bpp24.quad.frag bpp24.yuv.quad.frag
unscaled.quad.frag hdr.scaled.quad.frag hdr.unscaled.quad.frag hdr.bpp24.quad.frag hdr.bpp24.yuv.quad.frag
copy_vram.comp readback_pack.comp copy_vram.masked.comp resolve.scaled.comp resolve.hdr16.scaled.comp
resolve.msaa.scaled.comp resolve.hdr16.msaa.scaled.comp resolve.unscaled.comp resolve.msaa.unscaled.comp
msaa_resolve_weighted.comp msaa_resolve_weighted.sdr.comp flat.vert flat.unscaled.vert flat.frag floor.frag
textured.vert textured.unscaled.vert textured.frag textured.unscaled.frag textured.msaa.frag
textured.msaa.unscaled.frag flat.ceiling.frag textured.ceiling.frag textured.ceiling.unscaled.frag
textured.ceiling.msaa.frag textured.ceiling.msaa.unscaled.frag reduce_cached_color.comp blit_vram.scaled.comp
blit_vram.hdr16.scaled.comp blit_vram.masked.scaled.comp blit_vram.hdr16.masked.scaled.comp
blit_vram.cached.scaled.comp blit_vram.hdr16.cached.scaled.comp blit_vram.cached.masked.scaled.comp
blit_vram.hdr16.cached.masked.scaled.comp blit_vram.msaa.scaled.comp blit_vram.hdr16.msaa.scaled.comp
blit_vram.msaa.masked.scaled.comp blit_vram.hdr16.msaa.masked.scaled.comp blit_vram.msaa.cached.scaled.comp
blit_vram.hdr16.msaa.cached.scaled.comp blit_vram.msaa.cached.masked.scaled.comp
blit_vram.hdr16.msaa.cached.masked.scaled.comp blit_vram.unscaled.comp blit_vram.masked.unscaled.comp
blit_vram.cached.unscaled.comp blit_vram.cached.masked.unscaled.comp feedback.frag feedback.unscaled.frag
feedback.flat.frag feedback.msaa.frag feedback.msaa.resolved.frag feedback.msaa.unscaled.frag
feedback.msaa.flat.frag mipmap.vert mipmap.shifted.vert mipmap.energy.first.frag mipmap.resolve.frag
hdr.mipmap.resolve.frag analog.vert analog.downsample.frag analog.encode.frag analog.encode.pal.frag
analog.comb.frag analog.comb.pal.frag analog.demod.frag analog.demod.pal.frag analog.notch.comp
analog.notch.pal.comp analog.rgb.frag analog.rgb.pal.frag analog.resolve.frag analog.resolve.hdr.frag
hdr.bloom.bright.frag hdr.bloom.blur.frag hdr.bloom.down.frag hdr.bloom.down.karis.frag hdr.bloom.up.frag
hdr.post.frag mipmap.energy.frag mipmap.energy.blur.frag
""".split()

SPIRV_MAGIC = 0x07230203
EXEC_MODEL = {"vert": 0, "frag": 4, "comp": 5}  # SPIR-V ExecutionModel of OpEntryPoint


def run(cmd):
    p = subprocess.run(cmd, capture_output=True, text=True)
    return p.returncode, (p.stdout + p.stderr).strip()


def entry_model(words):
    """ExecutionModel of the first OpEntryPoint (opcode 15)."""
    i = 5
    while i < len(words):
        op = words[i] & 0xFFFF
        n = words[i] >> 16
        if n == 0:
            break
        if op == 15:
            return words[i + 1]
        i += n
    return None


def write_inc(words, path):
    lines = []
    for k in range(0, len(words), 8):
        lines.append(",".join("0x%08x" % w for w in words[k:k + 8]))
    with open(path, "w", newline="\n") as f:
        f.write("{" + ",\n".join(lines) + "}\n")


def reflect_line(module, spv):
    rc, out = run([SPIRV_CROSS, spv, "--reflect"])
    if rc != 0:
        return "%s: reflect failed: %s" % (module, out[:200])
    j = json.loads(out)
    parts = []
    for key in ("inputs", "outputs"):
        if key in j and j["entryPoints"][0]["mode"] != "comp":
            parts.append("%s=%s" % (key[:3], sorted((v["location"], v["type"]) for v in j[key])))
    res = []
    for key in ("textures", "separate_images", "images", "ubos", "ssbos", "subpass_inputs", "storage_images"):
        for v in j.get(key, []):
            res.append("%s s%d b%d %s%s" % (key, v.get("set", 0), v.get("binding", 0), v.get("type", ""),
                                            (" " + v["format"]) if "format" in v else ""))
    if res:
        parts.append("res=[" + "; ".join(res) + "]")
    for v in j.get("push_constants", []):
        t = j["types"][v["type"]]
        scalar = {"float": 4, "int": 4, "uint": 4, "bool": 4}
        vec = {"vec": "float", "ivec": "int", "uvec": "uint"}

        def tsize(name):
            if name in scalar:
                return scalar[name]
            for pre, base in vec.items():
                if name.startswith(pre) and name[len(pre):].isdigit():
                    return scalar[base] * int(name[len(pre):])
            return 0  # unknown (struct): reported as 0

        size = max((m["offset"] + tsize(m["type"]) for m in t["members"]), default=0)
        parts.append("push=" + ",".join("%s@%d" % (m["type"], m["offset"]) for m in t["members"])
                     + " (%d B used)" % size)
    sc = j.get("specialization_constants", [])
    if sc:
        parts.append("spec=" + ",".join("%d:%s" % (v["id"], v["name"] if "name" in v else "?") for v in sc))
    if "workgroup_size" in j["entryPoints"][0]:
        parts.append("local=%s" % j["entryPoints"][0]["workgroup_size"])
    return "%s: %s" % (module, " | ".join(parts))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default=os.path.join(HERE, "build"))
    ap.add_argument("--reflect", action="store_true")
    ap.add_argument("--only", nargs="*")
    a = ap.parse_args()

    for tool in (GLSLC, SPIRV_VAL):
        if not os.path.isfile(tool):
            sys.exit("missing tool: %s (set VULKAN_SDK_BIN)" % tool)
    assert len(MODULES) == 92 and len(set(MODULES)) == 92

    inc_dir = os.path.join(a.out, "shaders_vulkan", "prebuilt")
    spv_dir = os.path.join(a.out, "spv")
    os.makedirs(inc_dir, exist_ok=True)
    os.makedirs(spv_dir, exist_ok=True)

    failures = []
    manifest = []
    reflect = []
    for module in MODULES:
        if a.only and module not in a.only:
            continue
        stage = module.rsplit(".", 1)[1]
        real = os.path.join(HERE, module)
        src = real if os.path.isfile(real) else os.path.join(HERE, "stubs", "stub." + stage)
        kind = "real" if src == real else "stub"
        spv = os.path.join(spv_dir, module + ".spv")
        rc, out = run([GLSLC, "--target-env=vulkan1.0", "-fshader-stage=" + stage, "-Werror", "-O",
                       "-I", os.path.join(HERE, "include"), src, "-o", spv])
        if rc != 0:
            failures.append("%s: glslc: %s" % (module, out))
            continue
        rc, out = run([SPIRV_VAL, "--target-env", "vulkan1.0", spv])
        if rc != 0:
            failures.append("%s: spirv-val: %s" % (module, out))
            continue
        data = open(spv, "rb").read()
        words = list(struct.unpack("<%dI" % (len(data) // 4), data))
        if words[0] != SPIRV_MAGIC or words[1] != 0x00010000:
            failures.append("%s: unexpected SPIR-V header %08x %08x" % (module, words[0], words[1]))
            continue
        if entry_model(words) != EXEC_MODEL[stage]:
            failures.append("%s: wrong execution model" % module)
            continue
        write_inc(words, os.path.join(inc_dir, module + ".inc"))
        manifest.append("%-45s %-4s %6d B  sha1 %s  from %s" % (
            module, kind, len(data), hashlib.sha1(data).hexdigest()[:12], os.path.relpath(src, HERE)))
        if a.reflect and kind == "real" and os.path.isfile(SPIRV_CROSS):
            reflect.append(reflect_line(module, spv))

    with open(os.path.join(a.out, "MANIFEST.txt"), "w", newline="\n") as f:
        f.write("\n".join(manifest) + "\n")
    if reflect:
        with open(os.path.join(a.out, "reflect_summary.txt"), "w", newline="\n") as f:
            f.write("\n".join(reflect) + "\n")

    n_real = sum(1 for m in manifest if " real " in m)
    print("built %d modules (%d real, %d stub) -> %s" % (len(manifest), n_real, len(manifest) - n_real, inc_dir))
    if failures:
        print("FAILED %d:" % len(failures))
        for f in failures:
            print("  " + f)
        sys.exit(1)


if __name__ == "__main__":
    main()
