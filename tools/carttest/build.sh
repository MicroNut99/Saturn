#!/bin/sh
# build.sh <Jo Engine folder>: the RAM cart's test disc (docs/34) in ./out - game.cue + game.bin (or game.iso). No game data.
set -e
H=$(cd "$(dirname "$0")" && pwd); J=$(cd "$1" && pwd)
O=$H/out; mkdir -p $O/cd; cp $H/main.c $H/makefile $O/
[ -f $O/cd/0.bin ] || printf 'RAM CART TEST' > $O/cd/0.bin
cd $O && make JO_ENGINE_SRC_DIR=$J/jo_engine COMPILER_DIR=$J/Compiler JO_GLOBAL_MEMORY_SIZE_FOR_MALLOC=8192 > build.log 2>&1 || { grep -n ' error\|undefined' build.log | head; exit 1; }
ls -la $O/game.iso $O/game.cue $O/game.bin 2>/dev/null
