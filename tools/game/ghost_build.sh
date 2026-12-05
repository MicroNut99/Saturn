#!/bin/sh
# ghost_build.sh <rom folder> <coverage prefix> <out folder> (docs/17, 22): the PC check of the whole game - the
# translation of <prefix>.pcs / .flow (xlat.py), the runtime and the translation with the host's hook at every
# interrupt point (V33_HOST_AT: without it the host can give no interrupt where MAME took it, and the run parts from
# MAME at the boot), MAME's core (v33.cpp; nec_c.py's C one for V33C=1), the board model, the host.
#   <out>/ghost <rom folder> <gamelog folder>   (PROGRESS=<n>, STOPAT=<vblank>, COVOUT=<prefix>, ...: ghost.cpp)
set -e
H=$(cd "$(dirname "$0")" && pwd); V=$(cd "$H/../v33" && pwd); mkdir -p "$3"; O=$(cd "$3" && pwd)
python3 $V/xlat.py "$1" $O/gen.c "$2" --blocks --idle 3000:078c,3000:070c --ss e000 --exit-dead ${OPEN:+--open $OPEN} > $O/xlat.log
python3 $V/nec_c.py $O/v33c.c
gcc -O1 -DV33_HOST_AT -I$V -c $O/gen.c -o $O/gen.o
gcc -O2 -DV33_HOST_AT -I$V -c $V/rt_run.c -o $O/rt_run.o
gcc -O2 -I$V -c $O/v33c.c -o $O/v33c.o
gcc -O2 -I$V -I$H -c $H/m92m.c -o $O/m92m.o
g++ -O2 -I$V -c $V/v33.cpp -o $O/v33.o
g++ -O2 -I$V -I$H -c $H/ghost.cpp -o $O/ghost.o
g++ -O2 $O/ghost.o $O/gen.o $O/rt_run.o $O/v33.o $O/m92m.o $O/v33c.o -o $O/ghost
rm -f $O/gen.c
