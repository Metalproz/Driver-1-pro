#!/bin/sh
# C204: build the Tanner rules core for the host (harness = checks against Driver 2's numbers) and mipsel (PS1 path,
# Milestone 8: object size / no libgcc calls). Run from Git Bash: sh build.sh
set -e
cd "$(dirname "$0")"
mkdir -p out
TC=D:/recomps/tools/gcc-mipsel-none-elf-12.3.0/bin
HOSTCC=${RETCOMM_HOME:-$HOME/.local/share/retcomm}/toolchains/cmake-clang-v1/latest/bin/clang
MFLAGS="-O2 -march=r3000 -mtune=r3000 -mabi=32 -msoft-float -mno-abicalls -fno-pic -G0 -mno-gpopt -ffreestanding -fno-builtin"
$TC/mipsel-none-elf-gcc $MFLAGS -c tanner.c -o out/tanner_mips.o
$TC/mipsel-none-elf-size out/tanner_mips.o
$TC/mipsel-none-elf-nm -u out/tanner_mips.o
$HOSTCC -O1 -Wall -Wextra -o out/host_test.exe host_test.c tanner.c
out/host_test.exe
# C204 1c (Infrastructure #28): Driver 2 Tanner skeleton (mipsel size check) + the offline contact-sheet harness
# (needs work/tanner.tpk: python ../tanner_asset.py): out/tanner_sheet.ppm, rows = motions 0..7
$TC/mipsel-none-elf-gcc $MFLAGS -c tanner_draw.c -o out/tanner_draw_mips.o
$TC/mipsel-none-elf-size out/tanner_draw_mips.o
$TC/mipsel-none-elf-nm -u out/tanner_draw_mips.o
$HOSTCC -O2 -Wall -D_USE_MATH_DEFINES -o out/tanner_harness.exe tanner_harness.c
[ -f ../work/tanner.tpk ] && out/tanner_harness.exe ../work/tanner.tpk out/tanner_sheet.ppm 0 1024 2 || true
