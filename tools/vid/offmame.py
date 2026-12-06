# offmame.py <capture> <scan's csv> <out csv> (docs/32): each capture frame against the MAME frame scan.py matched: the
# 8 x 8 blocks with most of their pixels off that frame and off the three MAME frames before and after it (both pictures
# blurred a pixel: the capture is soft). Per frame with any: frame, MAME frame, blocks, their bounding box. Sprites the
# console dropped for a frame, a layer missing, a wrong tile; also where the console's timeline is not MAME's (the title's
# animations run on the blank count, the game's frames on its own).
import numpy as np, subprocess, sys
from PIL import Image
video, csv, out = sys.argv[1:4]
W, H = 320, 239
import ref
src = ref.src()
cache = {}
def mame(f):
    if f not in cache:
        if len(cache) > 400: cache.clear()
        cache[f] = np.asarray(Image.open(src[f]).convert('RGB'))[:H].astype(np.int16) if f in src else None
    return cache[f]
def blur(a):
    p = np.pad(a, ((1, 1), (1, 1), (0, 0)), mode='edge')
    return (p[:-2, :-2] + p[:-2, 1:-1] + p[:-2, 2:] + p[1:-1, :-2] + p[1:-1, 1:-1] + p[1:-1, 2:] + p[2:, :-2] + p[2:, 1:-1] + p[2:, 2:]) // 9
def frac(d, th): return (d[:232] > th).reshape(29, 8, 40, 8).mean((1, 3))
rows = {}
for l in open(csv):
    p = l.strip().split(','); rows[int(p[0])] = int(p[1])
p = subprocess.Popen(['ffmpeg', '-v', 'error', '-i', video, '-vf', 'crop=%s,scale=%d:%d:flags=area' % (ref.CROP, W, H), '-f', 'rawvideo', '-pix_fmt', 'rgb24', '-'], stdout=subprocess.PIPE)
fo = open(out, 'w'); n = 0; prev = None; pend = None
while True:
    raw = p.stdout.read(W * H * 3)
    if len(raw) < W * H * 3: break
    f = np.frombuffer(raw, dtype=np.uint8).reshape(H, W, 3).astype(np.int16)
    if pend is not None:
        k, cur, before = pend; mf = rows.get(k, -1); m = mame(mf) if mf >= 0 else None
        if m is not None:
            d = np.abs(blur(cur) - blur(m)).max(2)
            bad = frac(d, 56) > 0.6
            # off every MAME frame around it too (the capture's logic may be a frame or two from the matched one)
            for g in (mf - 3, mf - 2, mf - 1, mf + 1, mf + 2, mf + 3):
                mm = mame(g)
                if mm is not None: bad &= frac(np.abs(blur(cur) - blur(mm)).max(2), 56) > 0.6
            nb = int(bad.sum())
            if nb:
                ys, xs = np.nonzero(bad); fo.write('%d,%d,%d,%d,%d,%d,%d\n' % (k, mf, nb, xs.min(), ys.min(), xs.max(), ys.max()))
    pend = (n, f, prev if prev is not None else f); prev = f; n += 1
fo.close()
