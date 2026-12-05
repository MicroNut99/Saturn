#!/usr/bin/env python3
# attcmp.py <Ymir shots folder> <MAME snapshot folder> <frames list file> <offset> <Ymir frame>... (docs/31): each Ymir
# picture (shot_<frame>.ppm of the game build) against MAME's snapshots around it - the MAME frame it is nearest to and
# the pixels that differ there (colours at 5 bits a channel, as the Saturn has them). The snapshots are MAME's frames in
# the list file's order (mref/shots.lua).
import sys, numpy as np
from PIL import Image
yd, md, lf, off = sys.argv[1], sys.argv[2], sys.argv[3], int(sys.argv[4])
frames = [int(v) for v in open(lf).read().split(',')]
idx = {f: i for i, f in enumerate(frames)}
def q(im): return (np.asarray(im.convert('RGB'), dtype=np.uint8) >> 3)
for y in sys.argv[5:]:
    y = int(y); a = q(Image.open('%s/shot_%d.ppm' % (yd, y)))
    best = None
    for f in range(y - off - 700, y - off + 30):
        if f not in idx: continue
        b = q(Image.open('%s/%04d.png' % (md, idx[f])))
        if b.shape != a.shape: b = b[:a.shape[0], :a.shape[1]]
        d = int((a != b).any(axis=2).sum())
        if best is None or d < best[0]: best = (d, f)
    print('Ymir %5d: MAME frame %5d (Ymir - %d), %6d pixels differ' % (y, best[1], y - best[1], best[0]))
