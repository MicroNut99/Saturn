#!/bin/sh
# ymir_build.sh <gen.o> <rt_run.o> <out> - xcheck with the SH-2 build on Ymir's SH-2 (sh2ymir.h, -DXCHECK_YMIR).
# YMIR=<Ymir checkout>, built with: cmake -G Ninja -DCMAKE_BUILD_TYPE=Release -DYmir_LIBRARY_ONLY=ON (docs/06).
set -e
H=$(dirname "$0"); Y=${YMIR:-/home/claude/ext/Ymir}; B=$Y/build
D="-DNDEBUG -DTOML_EXCEPTIONS=0 -DYmir_DEV_ASSERTIONS=0 -DYmir_DEV_BUILD=1 -DYmir_ENABLE_DEVLOG=1 -DYmir_EXTRA_INLINING=1 -DYmir_FF_HOST_CD_DRIVES=1 -DYmir_core_STATIC_DEFINE"
I="-I$B/libs/ymir-core/include -I$Y/libs/ymir-core/include -I$Y/vendor/concurrentqueue/concurrentqueue -I$Y/vendor/fmt/include -I$Y/vendor/mio/include -I$Y/vendor/xxHash/xxHash -I$Y/vendor/libchdr/libchdr/include"
clang++ -std=gnu++20 -O2 -DV33_ICOUNT -DXCHECK_YMIR $D $I -I"$H" -o "$3" "$H/xcheck.cpp" "$H/v33.cpp" "$1" "$2" \
  $B/libs/ymir-core/libymir-core.a $B/libs/ymir-core/libymir-core-shaders.a $B/vendor/libchdr/libchdr-static.a \
  $B/vendor/libchdr/libchdr/deps/zstd-1.5.7/libzstd.a $B/vendor/libchdr/libchdr/deps/lzma-26.02/libchdr-lzma.a \
  $B/vendor/libchdr/libchdr/deps/miniz-3.1.2/libminiz.a $B/vendor/fmt/libfmt.a $B/vendor/xxHash/libxxHash.a -lpthread
