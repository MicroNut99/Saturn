#!/bin/bash
# rec.sh <rom path> <out dir> <hold frames> <cmd...> (docs/20): each sound command alone, MAME's sound into <out>/<cmd>.wav
# (11,025 Hz). The recordings are game data: the work folder only.
rp=$1; out=$2; hold=$3; shift 3; mkdir -p $out
for c in "$@"; do
  E_CMD=$c E_HOLD=$hold ${MAME:-/usr/games/mame} rtypeleo -rompath $rp -skip_gameinfo -nothrottle -video none -sound none \
    -samplerate 11025 -wavwrite $out/$c.wav -debug -debugger none -autoboot_script $(dirname $0)/eff.lua > /dev/null 2>&1
done
