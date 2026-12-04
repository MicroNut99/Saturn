#!/bin/sh
# bench_run.sh <ymir_run> <BIOS> <disc folder with game.cue + game.map> <frames> - runs the timing disc in Ymir with the
# 4 MB cart and prints its results (bench_out) as the console's screen does. YMIR_T: the memory model (docs/10).
set -e
A=$(grep "^ *0x[0-9a-f]* *bench_out$" "$3/game.map" | awk '{print $1}')
T=$(mktemp -d)
"$1" "$2" "$3/game.cue" "$4" "$T/last.ppm" "$A" 141 "$T/dump.txt" --cart > /dev/null
python3 - "$T/dump.txt" <<'EOF'
import sys
w=[int(l.split()[1],16) for l in open(sys.argv[1])]
print("done", w[1])
for k in range(w[2]):
    id_, fr, worst, mean, tot, ok, bad, nirq = w[3+8*k:11+8*k]
    print("%2d %8d %8d %s  frames %d bad %x irqs %d" % (k, worst, mean, {1:"OK",2:"NO FILE",3:"OVER"}.get(ok,"NG"), fr, bad, nirq))
mb=w[131:141]
print("mem x100  miss hit write:", mb[0:3], mb[3:6], mb[6:9], "empty", mb[9])
EOF
rm -rf "$T"
