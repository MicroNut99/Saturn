# scan.py <video> <out csv> [max frames]: every frame of a console capture against MAME's snapshots of the attract mode
# and against its own neighbours. Columns: n, mame frame (-1 none), mean diff to it, blocks off MAME (also off the frames
# +-1, +-2 around it), blocks unlike both neighbours (which agree with each other), the same blocks' bounding box.
import numpy as np, subprocess, sys, os
from PIL import Image
video, out = sys.argv[1], sys.argv[2]; maxn = int(sys.argv[3]) if len(sys.argv) > 3 else 10**9
W, H = 320, 239
import ref
src = ref.src()
frames = sorted(src)
M = np.zeros((len(frames), H, W, 3), dtype=np.uint8)      # (in memory: 2.2 GB)
for i, f in enumerate(frames): M[i] = np.asarray(Image.open(src[f]).convert('RGB'))[:H]
T = np.stack([M[i][::4, ::4].astype(np.int16).sum(2) for i in range(len(frames))]).reshape(len(frames), -1).astype(np.float32)   # thumbs
T -= T.mean(1, keepdims=True); T /= np.linalg.norm(T, axis=1, keepdims=True) + 1e-6
p = subprocess.Popen(['ffmpeg', '-v', 'error', '-i', video, '-vf', 'crop=%s,scale=%d:%d:flags=area' % (ref.CROP, W, H), '-f', 'rawvideo', '-pix_fmt', 'rgb24', '-'], stdout=subprocess.PIPE)
def blk(d): return d[:232].reshape(29, 8, 40, 8).mean((1, 3))          # 8 x 8 blocks' mean (29 x 40)
def dmap(a, b): return np.abs(a.astype(np.int16) - b.astype(np.int16)).max(2)
prev = []; cur = -1; n = 0; rows = []
fo = open(out, 'w')
buf = []           # (n, frame, mame idx, ref bad count, ref mean)
def temporal(a, b, c):   # b unlike a and c, a like c
    dab = blk(dmap(a, b)); dbc = blk(dmap(b, c)); dac = blk(dmap(a, c))
    m = (dab > 36) & (dbc > 36) & (dac < 12)
    return m
while n < maxn:
    raw = p.stdout.read(W * H * 3)
    if len(raw) < W * H * 3: break
    f = np.frombuffer(raw, dtype=np.uint8).reshape(H, W, 3)
    # the MAME frame: near the last one, else anywhere
    best = (1e9, -1)
    if cur >= 0:
        for j in range(max(0, cur - 3), min(len(frames), cur + 9)):
            d = float(dmap(f[::2, ::2], M[j][::2, ::2]).mean())
            if d < best[0]: best = (d, j)
    if best[0] > 14:
        t = f[::4, ::4].astype(np.int16).sum(2).reshape(-1).astype(np.float32); t -= t.mean(); t /= np.linalg.norm(t) + 1e-6
        c = T @ t; order = np.argsort(-c)[:6]
        for j in order:
            d = float(dmap(f[::2, ::2], M[j][::2, ::2]).mean())
            if d < best[0]: best = (d, int(j))
    refd, j = best
    nb = -1
    if j >= 0 and refd < 30:
        cur = j
        bad = np.ones((29, 40), dtype=bool)
        for k in range(max(0, j - 3), min(len(frames), j + 4)):
            if abs(frames[k] - frames[j]) > 3: continue
            bad &= blk(dmap(f, M[k])) > 40
        nb = int(bad.sum())
    else: cur = -1 if refd > 40 else cur
    buf.append((n, f.copy(), frames[j] if j >= 0 and refd < 30 else -1, nb, refd))
    if len(buf) == 3:
        m = temporal(buf[0][1], buf[1][1], buf[2][1]); nt = int(m.sum())
        ys, xs = np.nonzero(m); box = (int(xs.min()), int(ys.min()), int(xs.max()), int(ys.max())) if nt else (0, 0, 0, 0)
        q = buf[1]; fo.write('%d,%d,%.1f,%d,%d,%d,%d,%d,%d\n' % ((q[0], q[2], q[4], q[3], nt) + box)); buf.pop(0)
    n += 1
    if n % 1000 == 0: fo.flush(); print(n, file=sys.stderr)
fo.close()
