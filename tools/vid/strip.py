# strip.py <video|mame> <out> <first> <count> [step]: consecutive pictures in a row (capture frames, or MAME frames)
import numpy as np, subprocess, sys
import ref
from PIL import Image, ImageDraw
what, out, first, cnt = sys.argv[1], sys.argv[2], int(sys.argv[3]), int(sys.argv[4]); step = int(sys.argv[5]) if len(sys.argv) > 5 else 1
W, H = 320, 239; fr = [first + i * step for i in range(cnt)]; ims = []
if what == 'mame':
    src = ref.src()
    for f in fr: ims.append(np.asarray(Image.open(src[f]).convert('RGB'))[:H] if f in src else np.zeros((H, W, 3), np.uint8))
else:
    sel = '+'.join('eq(n\\,%d)' % f for f in fr)
    p = subprocess.run(['ffmpeg', '-v', 'error', '-i', what, '-vf', "select='%s',crop=%s,scale=%d:%d:flags=area" % (sel, ref.CROP, W, H), '-vsync', '0', '-f', 'rawvideo', '-pix_fmt', 'rgb24', '-'], stdout=subprocess.PIPE)
    for i in range(cnt):
        raw = p.stdout[i * W * H * 3:(i + 1) * W * H * 3]
        ims.append(np.frombuffer(raw, dtype=np.uint8).reshape(H, W, 3) if len(raw) == W * H * 3 else np.zeros((H, W, 3), np.uint8))
cols = 4; rows = (cnt + cols - 1) // cols
sheet = Image.new('RGB', (W * cols, (H + 12) * rows), (40, 40, 40)); dr = ImageDraw.Draw(sheet)
for i, im in enumerate(ims):
    x, y = (i % cols) * W, (i // cols) * (H + 12); sheet.paste(Image.fromarray(im), (x, y + 12)); dr.text((x + 2, y), str(fr[i]), fill=(255, 255, 0))
sheet.save(out)
