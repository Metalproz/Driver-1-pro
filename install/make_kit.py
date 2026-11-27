"""make_kit.py - C670 (Infrastructure #232, 26.11.): refresh the installer build kit from the dev tree.

The kit (driver_personal/install/kit/) is everything a fresh install needs on top of the upstream driver-recomp v0.3.6
release zip and this repository, so a build from a fresh clone matches the dev tree's build:

  kit/overlay/            whole-file copies of every psxrecomp/, recomp-ui/ and project-root file the dev tree changed or
                          added versus the pinned upstream zip (CMakeLists.txt, game.toml template, seeds/ghidra_funcs.txt,
                          the driver.personal preloaded manifest). Source / config only: no game code or data.
  kit/overlay.json        per file: upstream sha256 (null = new file) and kit sha256; apply_kit() refuses a base it
                          does not know, so a changed upstream is reported instead of silently mixed.
  kit/vulkan/             the Khronos Vulkan C headers (Apache-2.0 OR MIT) the renderer includes, so no Vulkan SDK is
                          needed (the renderer loads vulkan-1.dll dynamically: VK_NO_PROTOTYPES).
  kit/shaders/            the SPIR-V the build would compile with glslc: vk_shaders_spv.h (runtime/shaders) and the
                          C198 clean-room set (shaders_vulkan/prebuilt/*.inc + MANIFEST.txt). runtime.cmake uses them
                          when PSX_VK_PREBUILT_DIR is set (C670 block, inert otherwise).

    python make_kit.py --upstream DIR_OF_UNZIPPED_UPSTREAM [--tree APP] [--build-dir build-wip] [--check]

--check: only compare (exit 1 when the kit is stale). Never touches the dev tree.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
KIT = os.path.join(HERE, "kit")
APP_DEFAULT = os.path.abspath(os.path.join(HERE, "..", ".."))

# trees compared file by file against upstream
TREES = ["psxrecomp", "recomp-ui"]
# never part of the kit: generated game / BIOS code, BIOS images, build outputs, caches
SKIP_DIRS = {"generated", "__pycache__", "build", ".git"}
SKIP_FILES = {"SCPH1001.BIN"}
SKIP_EXT = {".pyc", ".bin", ".exe", ".dll", ".lib", ".a", ".o", ".obj", ".spv", ".png", ".jpg"}
# project-root files (dev tree path -> kit path); game.toml is a template (the disc roster lines are dropped)
ROOT_FILES = ["CMakeLists.txt", "game.toml", "seeds/ghidra_funcs.txt",
              "mods/preloaded/packages/driver.personal/1.0.0/manifest.toml"]
ROSTER_KEYS = ("discs", "disc_serials")
VK_HEADERS = ["vulkan/vk_platform.h", "vulkan/vulkan.h", "vulkan/vulkan_core.h", "vulkan/vulkan_win32.h",
              "vulkan/vulkan_beta.h"]


def sha(path: str) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for b in iter(lambda: f.read(1 << 20), b""):
            h.update(b)
    return h.hexdigest()


def walk(root: str):
    for d, dirs, files in os.walk(root):
        dirs[:] = sorted(x for x in dirs if x not in SKIP_DIRS)
        for f in sorted(files):
            if f in SKIP_FILES or os.path.splitext(f)[1].lower() in SKIP_EXT:
                continue
            yield os.path.relpath(os.path.join(d, f), root).replace("\\", "/")


def template_game_toml(data: bytes) -> bytes:
    """game.toml without the machine-specific disc roster (the launcher writes it)."""
    out = []
    for line in data.decode("utf-8").splitlines(keepends=True):
        k = line.split("=", 1)[0].strip()
        if k in ROSTER_KEYS:
            continue
        if k == "prelaunch":   # installs: the backend's Prepare (recipe-aware, cities only from ROOT/game) with their own
            # Python (main.cpp C670: {python} = ROOT\tools\python\python.exe); cwd = the project root
            line = 'prelaunch = "{python} driver_personal/install/backend.py prepare --root ."   # C670: installed copy\n'
        out.append(line)
    return "".join(out).encode("utf-8")


def plan(upstream: str, tree: str, build_dir: str):
    """[(kit_rel, source_path or bytes, upstream_sha or None)]"""
    items = []
    for t in TREES:
        for rel in walk(os.path.join(tree, t)):
            p = os.path.join(tree, t, rel)
            u = os.path.join(upstream, t, rel)
            if os.path.isfile(u):
                if sha(u) == sha(p):
                    continue
                items.append((t + "/" + rel, p, sha(u)))
            else:
                items.append((t + "/" + rel, p, None))
    for rel in ROOT_FILES:
        p = os.path.join(tree, rel)
        u = os.path.join(upstream, rel)
        data = open(p, "rb").read()
        if rel == "game.toml":
            data = template_game_toml(data)
        items.append((rel, data, sha(u) if os.path.isfile(u) else None))
    return items


def extras(tree: str, build_dir: str, vulkan_sdk: str):
    """(kit_rel, source) for the Vulkan headers and the prebuilt shaders."""
    out = []
    for h in VK_HEADERS:
        out.append(("vulkan/include/" + h, os.path.join(vulkan_sdk, "Include", h)))
    vk_video = os.path.join(vulkan_sdk, "Include", "vk_video")
    for f in sorted(os.listdir(vk_video)):
        out.append(("vulkan/include/vk_video/" + f, os.path.join(vk_video, f)))
    b = os.path.join(tree, build_dir)
    out.append(("shaders/vk_shaders_spv.h", os.path.join(b, "psx-runtime_vkgen", "vk_shaders_spv.h")))
    bt = os.path.join(b, "psx-runtime_beetle_shaders")
    out.append(("shaders/beetle/MANIFEST.txt", os.path.join(bt, "MANIFEST.txt")))
    pre = os.path.join(bt, "shaders_vulkan", "prebuilt")
    for f in sorted(os.listdir(pre)):
        out.append(("shaders/beetle/shaders_vulkan/prebuilt/" + f, os.path.join(pre, f)))
    return out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--upstream", required=True, help="unzipped Driver-Recomp-0.3.6-windows-x64.zip")
    ap.add_argument("--tree", default=APP_DEFAULT)
    ap.add_argument("--build-dir", default="build-wip", help="dev build dir holding the compiled shaders")
    ap.add_argument("--vulkan-sdk", default=os.environ.get("VULKAN_SDK", ""))
    ap.add_argument("--check", action="store_true")
    a = ap.parse_args()
    items = plan(a.upstream, a.tree, a.build_dir)
    files = {}
    for rel, src, base in items:
        data = src if isinstance(src, bytes) else open(src, "rb").read()
        files["overlay/" + rel] = (data, base)
    for rel, src in extras(a.tree, a.build_dir, a.vulkan_sdk):
        files[rel] = (open(src, "rb").read(), None)
    manifest = {"upstream": "driver-recomp v0.3.6 windows-x64", "files": {}}
    for rel, (data, base) in sorted(files.items()):
        if rel.startswith("overlay/"):
            manifest["files"][rel[8:]] = {"upstream_sha256": base, "sha256": hashlib.sha256(data).hexdigest()}
    mjson = json.dumps(manifest, indent=1, sort_keys=True) + "\n"
    stale = []
    for rel, (data, _b) in files.items():
        p = os.path.join(KIT, rel)
        if not os.path.isfile(p) or open(p, "rb").read() != data:
            stale.append(rel)
    have = set()
    if os.path.isdir(KIT):
        for rel in walk(KIT):
            if rel != "overlay.json":
                have.add(rel)
    extra = sorted(have - set(files) - {"overlay.json"})
    mpath = os.path.join(KIT, "overlay.json")
    mstale = not os.path.isfile(mpath) or open(mpath, encoding="utf-8").read() != mjson
    print("kit: %d files (%d overlay, %d new upstream-less), %d stale, %d to remove, manifest %s" % (
        len(files), len(items), sum(1 for i in items if i[2] is None), len(stale), len(extra),
        "stale" if mstale else "ok"))
    for r in stale[:20]:
        print("  stale", r)
    for r in extra[:20]:
        print("  extra", r)
    if a.check:
        return 1 if (stale or extra or mstale) else 0
    for rel in stale:
        p = os.path.join(KIT, rel)
        os.makedirs(os.path.dirname(p), exist_ok=True)
        open(p, "wb").write(files[rel][0])
    for rel in extra:
        os.remove(os.path.join(KIT, rel))
    open(mpath, "w", encoding="utf-8", newline="\n").write(mjson)
    print("kit written:", KIT)
    return 0


if __name__ == "__main__":
    sys.exit(main())
