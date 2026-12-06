#!/bin/sh
# open_iter.sh: the PC check built with sat/open.txt, run over the MAME logs (docs/29: glog2-glog7; docs/37: glog8 the
# ending, glog9 games lost, glog10 CONTINUE taken, glog11 GAME OVER with a score); the subroutines called from the
# fallback gathered into open.txt - run until the list stands. Each log's fallback counts and ways are left in the
# scratchpad (fb_<log>.txt, cov_<log>.pcs / .flow) for covadd.py. COVER: the coverage's prefix.
S=/tmp/claude-0/-home-claude/2d82e537-4a9b-575d-9a86-5648432adec0/scratchpad
cd /home/claude/saturn/tools/game && rm -rf $S/gh && OPEN=/home/claude/rtwork/sat/open.txt sh ghost_build.sh /home/claude/rtwork/gfx ${COVER:-/home/claude/rtwork/sat/game2g} $S/gh 2>&1 | grep -i " error" | head -3
grep "open sub" $S/gh/xlat.log; rm -f $S/gh/gen.o; cd $S/gh
printf '%s\n' "glog7:NOPOKE=1" "glog4:NOPOKE=1" "glog3:NOPOKE=1" "glog2:X=1" "glog5:NOPOWER=1" "glog6:NOPOWER=1 TWOPLAYER=1" \
  "glog8:NOPOKE_FROM=66640" "glog9:NOPOKE_FROM=7000" "glog10:NOPOKE_FROM=13500" "glog11:NOPOKE_FROM=13500" |
  xargs -P 2 -I{} sh -c 'l="{}"; g=${l%%:*}; e=${l#*:}; env $e CALLEES='$S'/cal_$g.txt FBCOUNT='$S'/fb_$g.txt COVOUT='$S'/cov_$g ./ghost /home/claude/rtwork/gfx /home/claude/rtwork/$g 2>&1 | grep -v "on MAME.s core: " | tail -2 | cut -c1-330 | sed "s/^/$g /"'
cat $S/cal_*.txt /home/claude/rtwork/sat/open.txt | sort -u > $S/open_new.txt; wc -l < /home/claude/rtwork/sat/open.txt; wc -l < $S/open_new.txt; cp $S/open_new.txt /home/claude/rtwork/sat/open.txt
