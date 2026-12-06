"""shotcmp.py <folder> <frame> ... (docs/33): Ymir's pictures (shots.sh: shot_<frame>.ppm) against MAME's attract-mode
snapshots (rtwork/mref: list_a/b/c.txt, snapa/b/c - docs/32) - for each, the MAME frame nearest to it and the pixels that
differ; with frames 3900 and 5600, demo 1's game frames a second."""
import numpy as np, sys
from PIL import Image
M='/home/claude/rtwork/mref/'
src = {}
for lst, d in (('list_a.txt', 'snapa'), ('list_b.txt', 'snapb'), ('list_c.txt', 'snapc')):
    for i, v in enumerate(open(M+lst).read().split(',')): src[int(v)] = M+'%s/rtypeleo/%04d.png' % (d, i)
cache={}
def mame(f):
    if f not in cache:
        if len(cache) > 1500: cache.clear()
        cache[f]=np.asarray(Image.open(src[f]).convert('RGB'), dtype=np.int16) >> 3
    return cache[f]
d=sys.argv[1]; res={}
for y in [int(a) for a in sys.argv[2:]]:
    A = np.asarray(Image.open('%s/shot_%d.ppm' % (d, y)).convert('RGB'), dtype=np.int16) >> 3
    best=None
    for f in range(max(500, y-3100), y-1900):
        if f not in src: continue
        n=int((np.abs(A-mame(f)).max(2)>0).sum())
        if best is None or n<best[0]: best=(n,f)
        if n==0: break
    res[y]=best[1]; print('Ymir %d: MAME frame %d (Ymir - %d), %d pixels differ' % (y, best[1], y-best[1], best[0]))
if 3900 in res and 5600 in res: print('demo 1: %.1f game frames a second' % ((res[5600]-res[3900])/1700*60))
