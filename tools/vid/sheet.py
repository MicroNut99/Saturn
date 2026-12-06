# sheet.py <video> <csv> <out png> <frame>... : each frame's picture (the capture), the MAME frame the scan matched, and
# where they differ - one row a frame; with -n: the frame before and after instead of MAME
import numpy as np, subprocess, sys
from PIL import Image, ImageDraw
video, csv, out = sys.argv[1:4]; args = sys.argv[4:]; neigh = '-n' in args; fr = [int(a) for a in args if a != '-n']
W, H = 320, 239
import ref
src = ref.src()
rows = {}
for l in open(csv):
    p = l.strip().split(','); rows[int(p[0])] = p
want = set()
for f in fr: want |= {f - 1, f, f + 1} if neigh else {f}
sel = '+'.join('eq(n\\,%d)' % f for f in sorted(want))
p = subprocess.run(['ffmpeg', '-v', 'error', '-i', video, '-vf', "select='%s',crop=%s,scale=%d:%d:flags=area" % (sel, ref.CROP, W, H), '-vsync', '0', '-f', 'rawvideo', '-pix_fmt', 'rgb24', '-'], stdout=subprocess.PIPE)
got = {}
for i, f in enumerate(sorted(want)):
    raw = p.stdout[i * W * H * 3:(i + 1) * W * H * 3]
    if len(raw) == W * H * 3: got[f] = np.frombuffer(raw, dtype=np.uint8).reshape(H, W, 3)
sheet = Image.new('RGB', (W * 3, (H + 12) * len(fr)), (40, 40, 40)); dr = ImageDraw.Draw(sheet)
for k, f in enumerate(fr):
    y = k * (H + 12)
    if f not in got: continue
    a = got[f]; r = rows.get(f)
    if neigh:
        ims = [got.get(f - 1, a), a, got.get(f + 1, a)]; lab = 'frame %d: before, it, after   (%s)' % (f, ','.join(r[1:5]) if r else '')
    else:
        mf = int(r[1]) if r else -1
        m = np.asarray(Image.open(src[mf]).convert('RGB'))[:H] if mf in src else np.zeros_like(a)
        d = np.abs(a.astype(np.int16) - m.astype(np.int16)).max(2).astype(np.uint8)
        ims = [a, m, np.stack([d, d, d], 2)]; lab = 'frame %d (%.2f s): capture, MAME %d, difference   blocks off %s, unlike neighbours %s' % (f, f / 60.0, mf, r[3] if r else '?', r[4] if r else '?')
    for j, im in enumerate(ims): sheet.paste(Image.fromarray(im), (j * W, y + 12))
    dr.text((2, y), lab, fill=(255, 255, 0))
sheet.save(out)
