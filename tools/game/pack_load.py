#!/usr/bin/env python3
# pack_load.py <picture> <out folder> (docs/30): the loading screen's picture -> LOAD.BIN, 320 x 240 words of the
# Saturn's 15-bit colour (0x8000 | blue << 10 | green << 5 | red, big-endian), shown on NBG1's bitmap while the files
# are read (main.c). Any size: scaled to cover 320 x 240 and cut at the middle. The picture is the owner's art: LOAD.BIN
# lives in the work folder, never in the repository.
import sys, os, struct
from PIL import Image
im = Image.open(sys.argv[1]).convert('RGB')
w, h = im.size
if (w, h) != (320, 240):
    s = max(320 / w, 240 / h); im = im.resize((max(320, round(w * s)), max(240, round(h * s))), Image.LANCZOS)
    w, h = im.size; im = im.crop(((w - 320) // 2, (h - 240) // 2, (w - 320) // 2 + 320, (h - 240) // 2 + 240))
out = bytearray()
for r, g, b in im.getdata(): out += struct.pack('>H', 0x8000 | (b >> 3) << 10 | (g >> 3) << 5 | (r >> 3))
open(os.path.join(sys.argv[2], 'LOAD.BIN'), 'wb').write(out)
print('pack_load: LOAD.BIN %d bytes' % len(out))
