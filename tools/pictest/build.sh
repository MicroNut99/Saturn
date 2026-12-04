#!/bin/sh
# build.sh <Jo Engine folder> <folder with G.BIN and W*.BIN (pack.py)> - the picture replay disc (game.cue/.bin) in
# ./out. The data files are game data: never committed.
set -e
H=$(cd "$(dirname "$0")" && pwd); J=$(cd "$1" && pwd)
O=$H/out; rm -rf $O/cd; mkdir -p $O/cd
cp $H/main.c $H/makefile $H/../pic/satconv.c $H/../pic/satconv.h $O/; cp "$2"/G.BIN "$2"/W*.BIN $O/cd/
cd $O && make EXTRA="${EXTRA:-}" JO_GLOBAL_MEMORY_SIZE_FOR_MALLOC=65536 JO_COMPILE_WITH_LOW_WORK_RAM_CODE=0 JO_ENGINE_SRC_DIR=$J/jo_engine COMPILER_DIR=$J/Compiler > build.log 2>&1 || { tail -30 build.log; exit 1; }
grep -E "^ *0x[0-9a-f]+ +(pic_snap|pic_stat)$" game.map
