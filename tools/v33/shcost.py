#!/usr/bin/env python3
"""shcost.py - the SH-2 cost of the translated program a frame, from xcheck's block counts run on the SH-2 build
(SH=<dir> BLOCKS=1 BLKCOUNT=<file>: each block's runs and the SH-2 instructions they took, counted by sh2sim). The wait
loop (3078Ch/30792h) is left out: the Saturn waits for the blank there. DISPATCH (20): SH-2 instructions to find and
call a block.   shcost.py <count files>..."""
import sys, os
IDLE = {'3000:078c', '3000:0792'}
DISPATCH = int(os.environ.get('DISPATCH', '20'))
print('window  V33/frame  SH-2/frame (blocks)  +dispatch  SH-2 per V33   blocks/frame')
for f in sys.argv[1:]:
    lines = open(f).read().split('\n'); frames = int(lines[0].split()[1])
    vi = si = nb = 0
    for l in lines[1:]:
        if not l: continue
        k, n, c, shi = l.split(); n, c, shi = int(n), int(c), int(shi)
        if k in IDLE: continue
        vi += n * c; si += shi; nb += c
    print('%6s %9.0f %14.0f %14.0f   %5.1f %12.0f' % (os.path.basename(f)[:-4], vi / frames, si / frames, (si + DISPATCH * nb) / frames,
          (si + DISPATCH * nb) / max(vi, 1), nb / frames))
