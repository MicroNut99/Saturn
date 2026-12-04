#!/bin/sh
# make_disc.sh <game.iso> <tracks folder> <out folder> (docs/20): the game disc with its songs - game.iso (the game
# build's data track, tools/game/sat/build.sh) and the soundtrack's Track02.wav-Track11.wav (the owner's music\mdplus:
# 44,100 Hz, 16 bits, stereo) as one game.bin + game.cue, as Jo Engine lays them out (JoEngineIsoToBin: 2 s after the
# data track, 2 s before the first song). Run where the tracks are (the owner's PC): they and the disc are game data.
set -e
I=$(cd "$(dirname "$1")" && pwd)/$(basename "$1"); T=$(cd "$2" && pwd); mkdir -p "$3"; O=$(cd "$3" && pwd)
# (Jo Engine's converter, built from its source: ISOTOBIN_C=<Jo Engine>/Compiler/COMMON/JoEngineIsoToBin.c)
X=${TMPDIR:-/tmp}/isotobin.$$
cc -O2 -o "$X" "${ISOTOBIN_C:?ISOTOBIN_C=<Jo Engine>/Compiler/COMMON/JoEngineIsoToBin.c}"
cd "$O"
{ printf 'FILE "%s" BINARY\n  TRACK 01 MODE1/2048\n    INDEX 01 00:00:00\n    POSTGAP 00:02:00\n' "$I"
  for n in 02 03 04 05 06 07 08 09 10 11; do
    printf 'FILE "%s/Track%s.wav" WAVE\n  TRACK %s AUDIO\n' "$T" $n $n
    [ $n = 02 ] && printf '    PREGAP 00:02:00\n'
    printf '    INDEX 01 00:00:00\n'
  done; } > tracks.cue
"$X" "$I" game.bin tracks.cue
mv tracks.cue game.cue
rm -f "$X"   # (outside the folder: the owner's connected folders allow no deleting)
ls -la game.bin game.cue
