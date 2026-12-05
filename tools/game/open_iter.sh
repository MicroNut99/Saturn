#!/bin/sh
# open_iter.sh: the PC check built with sat/open.txt, run over the six MAME logs; the subroutines called from the
# fallback gathered into open.txt (docs/29) - run until the list stands
S=/tmp/claude-0/-home-claude/2d82e537-4a9b-575d-9a86-5648432adec0/scratchpad
cd /home/claude/saturn/tools/game && rm -rf $S/gh && OPEN=/home/claude/rtwork/sat/open.txt sh ghost_build.sh /home/claude/rtwork/gfx ${COVER:-/home/claude/rtwork/sat/game2e} $S/gh 2>&1 | grep -i " error" | head -3
grep "open sub" $S/gh/xlat.log; rm -f $S/gh/gen.o; cd $S/gh
for l in "glog7:NOPOKE=1" "glog4:NOPOKE=1" "glog3:NOPOKE=1" "glog2:X=1" "glog5:NOPOWER=1" "glog6:NOPOWER=1 TWOPLAYER=1"; do g=${l%%:*}; e=${l#*:}
  env $e CALLEES=$S/cal_$g.txt ./ghost /home/claude/rtwork/gfx /home/claude/rtwork/$g 2>&1 | grep -v "on MAME's core: " | tail -2 | cut -c1-200 | sed "s/^/$g /"; done
cat $S/cal_*.txt /home/claude/rtwork/sat/open.txt | sort -u > $S/open_new.txt; wc -l < /home/claude/rtwork/sat/open.txt; wc -l < $S/open_new.txt; cp $S/open_new.txt /home/claude/rtwork/sat/open.txt
