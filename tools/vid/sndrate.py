#!/usr/bin/env python3
# sndrate.py <capture.wav> <from s> <to s> <reference.wav> <from s> <to s>  (docs/38)
# Is a capture's sound the reference's at another speed? The strongest spectral peaks of the same effect in both
# (the reference: Ymir's YMIR_WAV, or a capture known right), strongest first, and each pair's ratio. One ratio for
# every pair = the same samples played at 1/ratio of the speed. Make the wavs with
#   ffmpeg -i capture.mp4 -ac 1 -ar 48000 capture.wav
# V18 on the console, the title's effect 6D: ten pairs at 7.826-7.828; V17: 1.0001.
import sys, wave
import numpy as np
def load(p):
    w = wave.open(p); n = w.getnchannels(); sr = w.getframerate()
    x = np.frombuffer(w.readframes(w.getnframes()), dtype=np.int16).astype(float).reshape(-1, n).mean(axis=1)
    return x, sr
def peaks(x, sr, t0, t1, count=10):
    s = x[int(t0 * sr):int(t1 * sr)]; s = s - s.mean()
    N = 1 << 22
    f = np.abs(np.fft.rfft(s * np.hanning(len(s)), N)); fr = np.fft.rfftfreq(N, 1 / sr)
    out = []
    for i in np.argsort(f)[::-1]:
        if fr[i] > 10 and all(abs(fr[i] - o) > max(3, 0.03 * o) for o in out): out.append(fr[i])
        if len(out) >= count: break
    return out
a, sa = load(sys.argv[1]); b, sb = load(sys.argv[4])
pa = peaks(a, sa, float(sys.argv[2]), float(sys.argv[3])); pb = peaks(b, sb, float(sys.argv[5]), float(sys.argv[6]))
for x, y in zip(pa, pb): print('capture %9.3f Hz   reference %9.3f Hz   reference / capture %.4f' % (x, y, y / x))
