# piccmp.py: the replay disc in Ymir (pic_ymir/snap_<k+1><n>.ppm, picrun.sh) against the PC model (pic_model/m<w>_<n>.ppm, m92ref M92_SAT=1 M92_SATPPM=...) - pixels that differ a frame (docs/16)
import sys
from PIL import Image, ImageChops
W = [3704, 6029, 15957, 16264, 24315, 29552, 33362, 37400, 43135, 49592, 53648, 61680]
tot = 0
for k, w in enumerate(W):
    res = []
    for n in range(1, 7):
        try:
            a = Image.open('/home/claude/rtwork/pic_ymir/snap_%x.ppm' % ((k + 1) << 8 | n)).convert('RGB')
            b = Image.open('/home/claude/rtwork/pic_model/m%d_%d.ppm' % (w, n)).convert('RGB')
        except FileNotFoundError: res.append('-'); continue
        a5 = a.point(lambda v: v >> 3); b5 = b.point(lambda v: v >> 3)
        d = ImageChops.difference(a5, b5).convert('L').point(lambda v: 255 if v else 0)
        c = sum(1 for v in d.getdata() if v); res.append(str(c)); tot += c
    print(w, ' '.join(res))
print('total', tot)
