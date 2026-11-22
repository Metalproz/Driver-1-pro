#!/bin/sh
# C268 U1 (Infrastructure #75): build the Driver 2 mission core for the host (offline logic tests on MISSIONS.BLK) and
# mipsel (PS1 path, Milestone 8: object size / no libgcc calls). Run from Git Bash: sh build.sh
# The BLK comes from the player's D2 disc (inputs.py d2_MISSIONS.BLK -> setup cache); never committed.
set -e
cd "$(dirname "$0")"
mkdir -p out
TC=D:/recomps/tools/gcc-mipsel-none-elf-12.3.0/bin
HOSTCC=${RETCOMM_HOME:-$HOME/.local/share/retcomm}/toolchains/cmake-clang-v1/latest/bin/clang
MFLAGS="-O2 -march=r3000 -mtune=r3000 -mabi=32 -msoft-float -mno-abicalls -fno-pic -G0 -mno-gpopt -ffreestanding -fno-builtin"
$TC/mipsel-none-elf-gcc $MFLAGS -Wall -c u2_core.c -o out/u2_core_mips.o
$TC/mipsel-none-elf-size out/u2_core_mips.o
echo "undefined symbols (must be none):"; $TC/mipsel-none-elf-nm -u out/u2_core_mips.o
# #78: the stream-car sim core (Driver 2's car physics, u2_carsim.c) - mipsel size / symbols + the offline harness
$TC/mipsel-none-elf-gcc $MFLAGS -Wall -c u2_carsim.c -o out/u2_carsim_mips.o
$TC/mipsel-none-elf-size out/u2_carsim_mips.o
echo "undefined symbols (must be none):"; $TC/mipsel-none-elf-nm -u out/u2_carsim_mips.o
$HOSTCC -O2 -Wall -o out/u2_simtest.exe u2_simtest.c u2_carsim.c
$HOSTCC -O1 -Wall -Wextra -o out/u2_host_test.exe u2_host_test.c u2_core.c
BLK=$(python fetch_blk.py | tail -1)
out/u2_host_test.exe "$BLK"
