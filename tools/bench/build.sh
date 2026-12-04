#!/bin/sh
# build.sh <Jo Engine folder> <gen_sat.c> <folder with the W*.BIN windows> - the timing build's disc (game.cue/.bin)
# in this folder's copy at ./out. The windows and the disc are game data: never committed.
set -e
H=$(cd "$(dirname "$0")" && pwd); J=$(cd "$1" && pwd); V=$(cd "$H/../v33" && pwd)
O=$H/out; mkdir -p $O/cd; cp $H/main.c $H/bench_glue.c $H/bench.h $H/makefile $O/; cp "$3"/W*.BIN $O/cd/
CC=$J/Compiler/LINUX/bin/sh-none-elf-gcc-8.2.0
F="-O2 -m2 -ffreestanding $EXTRA -DV33_SAT -DV33_ICOUNT -DV33_HBITS=13 -I$V"
# (the compiled code is kept in out/cache by the flags and the source: the configurations only move it)
K=$(echo "$F" | cat - "$2" $V/rt.h | md5sum | cut -c1-12); mkdir -p $O/cache
[ -f $O/cache/$K.o ] || $CC $F -ffunction-sections -c "$2" -o $O/cache/$K.o
cp $O/cache/$K.o $O/gen_sat.o
# where the translated functions run: HOT=<file of function names> stay in RAM-H, the rest goes to the low work RAM
# (Jo Engine's JO_LOW_WORK_RAM section, copied there at start); without HOT, all of them in the low work RAM
[ "${HOT:-}" = all ] || python3 $H/place.py $O/gen_sat.o "${HOT:-}" $J/Compiler/LINUX/bin/sh-none-elf-objcopy
$CC $F -c $V/rt_run.c -o $O/rt_run.o
cd $O && make EXTRA="$EXTRA" V33_E_AT=${V33_E_AT:-} JO_GLOBAL_MEMORY_SIZE_FOR_MALLOC=${HEAP:-65536} JO_COMPILE_WITH_LOW_WORK_RAM_CODE=1 JO_ENGINE_SRC_DIR=$J/jo_engine COMPILER_DIR=$J/Compiler V33_DIR=$V
