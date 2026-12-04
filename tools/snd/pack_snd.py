#!/usr/bin/env python3
"""pack_snd.py <wav dir> <out SND.BIN> - R-Type Leo Saturn (docs/20): the game's sound effects for the SCSP's 512 KB.

<wav dir>: rec.sh's recordings, one MAME run a command (<cmd>.wav, 11,025 Hz; the main CPU suspended at frame 400, the
command at 403). Each: mono, from frame 395, cut to its sound (1 % of the loudest effect's peak), one gain for all (the
loudest peak at 127: the game's own balance), 8-bit signed. An effect of up to 6,000 samples (0.54 s) stays at 11,025
Hz; a longer one is resampled to 7,350 Hz (2 % of the effects' energy is above 3.7 kHz): all 100 fit in 512 KB.

The file (big-endian): 'RTSN', u16 count, u16 0, then 12 bytes an effect (u8 command, u8 rate - 0 11,025 Hz, 1 7,350 -,
u16 0, u32 offset in the SCSP's RAM, u32 length in samples), then the samples as they go into the SCSP's RAM from
address 0. Game data: the work folder only."""
import sys, os, glob, struct, wave
import numpy as np
from scipy.signal import resample_poly

wdir, outp = sys.argv[1:3]
FPS = 59.94
segs = []
for f in sorted(glob.glob(os.path.join(wdir, '*.wav'))):
    w = wave.open(f); sr = w.getframerate(); assert sr == 11025 and w.getnchannels() == 2 and w.getsampwidth() == 2
    r = np.frombuffer(w.readframes(w.getnframes()), '<i2').astype(np.float64)
    m = (r[0::2] + r[1::2]) / 2
    segs.append((int(os.path.basename(f)[:-4], 16), m[int(395 * sr / FPS):]))
peak = max(np.abs(s).max() for c, s in segs)
thr = peak * 0.01
tab = b''; data = b''; n = 0; slow = 0
for c, s in segs:
    loud = np.nonzero(np.abs(s) > thr)[0]
    if not len(loud): continue
    s = s[max(0, loud[0] - 32):loud[-1] + 1]
    rate = 0
    if len(s) > 6000:
        s = resample_poly(s, 2, 3); rate = 1; slow += 1
    q = np.clip(np.round(s * 127 / peak), -127, 127).astype(np.int8).tobytes()
    tab += struct.pack('>BBHII', c, rate, 0, len(data), len(q)); data += q; n += 1
    while len(data) & 3: data += b'\0'
assert len(data) <= 0x80000, 'past the SCSP RAM: %d bytes' % len(data)
open(outp, 'wb').write(b'RTSN' + struct.pack('>HH', n, 0) + tab + data)
print('%s: %d effects (%d at 7,350 Hz), %d bytes of samples (%.1f KB of 512)' % (outp, n, slow, len(data), len(data) / 1024))
