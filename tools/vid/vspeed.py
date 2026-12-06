# vspeed.py <folder of capture frames, one a second: ffmpeg -vf "fps=1,scale=320:240" t%03d.png> (docs/32): each
# picture's nearest MAME frame (small grey pictures, correlation) - the MAME frames between two seconds are the game's
# frames a second. Prints: second, MAME frame, correlation.
import numpy as np, glob, sys
from PIL import Image
import ref
src = ref.src(); frames = sorted(src)
vf = sorted(glob.glob(sys.argv[1] + '/t*.png'))
acc = np.zeros((240, 320))
for f in vf[len(vf) // 4::4]: acc += np.asarray(Image.open(f).convert('L'), dtype=float)
cols = np.where(acc.mean(0) > 12)[0]; rows = np.where(acc.mean(1) > 12)[0]
box = (cols[0], rows[0], cols[-1] + 1, rows[-1] + 1)          # (the game's picture in the capture)
W, H = 48, 36
def thumb(im):
    a = np.asarray(im.convert('L').resize((W, H), Image.BILINEAR), dtype=np.float32); a -= a.mean(); n = np.linalg.norm(a); return a / (n if n else 1)
M = np.stack([thumb(Image.open(src[f])).ravel() for f in frames])
for k, f in enumerate(vf):
    c = M @ thumb(Image.open(f).crop(box)).ravel(); j = int(c.argmax())
    print(k + 1, frames[j], '%.3f' % c[j])
