# mself.py (docs/32): MAME's own single frames - blocks unlike the frame before and after, which agree with each other
# (scan.py's test) - so that a capture's single-frame events can be told from the game's own (a flash, a blinking logo,
# an effect drawn every second frame). Writes mself.txt: frame, blocks, bounding box.
import numpy as np
from PIL import Image
import ref
src = ref.src()
frames = sorted(src)
def ld(f): return np.asarray(Image.open(src[f]).convert('RGB'))[:239]
def blk(d): return d[:232].reshape(29, 8, 40, 8).mean((1, 3))
def dmap(a, b): return np.abs(a.astype(np.int16) - b.astype(np.int16)).max(2)
a = ld(frames[0]); b = ld(frames[1]); out = []
for i in range(2, len(frames)):
    c = ld(frames[i])
    m = (blk(dmap(a, b)) > 36) & (blk(dmap(b, c)) > 36) & (blk(dmap(a, c)) < 12)
    n = int(m.sum())
    if n >= 20: ys, xs = np.nonzero(m); out.append((frames[i - 1], n, int(xs.min()), int(ys.min()), int(xs.max()), int(ys.max())))
    a, b = b, c
open('mself.txt', 'w').write('\n'.join(','.join(map(str, o)) for o in out) + '\n')
print(len(out)); print(out[:60])
