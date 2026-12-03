#!/usr/bin/env python3
"""Step 1's tables (docs/02) from the MAME runs:
   measure.lua  -> full_frames.txt, full_areas.txt and the debugger's debug.log (S/E: the main loop's start and wait)
   measure2.lua -> m2_vis.txt, m2_io.txt, m2_areas.txt
   trace.lua    -> tr/*.txt (the main CPU's instructions in 3-frame windows)
Usage: report.py <folder with those files>"""
import collections, glob, os, re, sys
D = sys.argv[1] if len(sys.argv) > 1 else '.'
FC = 150000                                         # the V33's cycles a frame (MAME: 9 MHz, 60 frames a second)
F = [l.split() for l in open(os.path.join(D, 'full_frames.txt'))]
area = {int(f[0]): int(f[1]) for f in F}
busy = collections.defaultdict(list); S = None
for l in open(os.path.join(D, 'debug.log')):
    p = l.split()
    if not p or p[0] not in ('S', 'E'): continue
    c, fr = int(p[1]), int(p[2])
    if p[0] == 'S': S = (c, fr)
    elif S: busy[area.get(S[1], -9)].append(c - S[0]); S = None
def st(v):
    v = sorted(v); n = len(v); return sum(v) / n, v[n // 2], v[int(n * .99)], v[-1]
print('main loop busy, cycles of %d a frame (mean / median / 99th %% / max)' % FC)
for a in range(6):
    m, p50, p99, mx = st(busy[a]); print('  area %d  %6.0f %6d %6d %6d  (%.0f%% / %.0f%%)' % (a + 1, m, p50, p99, mx, 100 * m / FC, 100 * mx / FC))
V = [list(map(int, l.split())) for l in open(os.path.join(D, 'm2_vis.txt'))]
print('on screen a frame (mean / 99th % / max): layers, distinct bg tiles, sprites, distinct sprite tiles')
for a in range(6):
    rows = [v for v in V if v[1] == a]
    def s(i):
        x = sorted(r[i] for r in rows); n = len(x); return '%d/%d/%d' % (sum(x) // n, x[int(n * .99)], x[-1])
    print('  area %d  layers %s  bg %s  sprites %s  sprite tiles %s' % (a + 1, s(2), s(4), s(5), s(6)))
for l in open(os.path.join(D, 'm2_areas.txt')):
    q = l.split(); print('  area %d: %s frames, %s distinct bg tiles and %s distinct sprite tiles seen' % (int(q[1]) + 1, q[3], q[5], q[7]))
cols = ['vram words', 'palette words', 'sprite words']
print('the CPU writes a frame (mean / 99th % / max)')
for a in range(6):
    rows = [f for f in F if int(f[1]) == a]
    out = []
    for i, c in enumerate(cols):
        v = sorted(int(r[3 + i]) for r in rows); n = len(v); out.append('%s %d/%d/%d' % (c, sum(v) // n, v[int(n * .99)], v[-1]))
    print('  area %d  ' % (a + 1) + '  '.join(out))
spl = collections.defaultdict(collections.Counter)
for l in open(os.path.join(D, 'm2_io.txt')):
    p = l.split(); a = int(p[1]); lines = set()
    for w in p[2:]:
        vp = int(w.split('@')[1])
        if 8 <= vp < 248: lines.add(vp)
    spl[a][tuple(sorted(lines))] += 1
print('lines with video port writes inside the picture')
for a in range(6): print('  area %d ' % (a + 1), spl[a].most_common(3))
print('instructions a frame in the trace windows (the wait loop left out)')
for f in sorted(glob.glob(os.path.join(D, 'tr', 'a*.txt'))):
    n = 0; prev = ''
    for l in open(f):
        m = re.match(r'\s*\(loops for (\d+) instructions\)', l)
        if m:
            if not prev.startswith(('3078C', '30792')): n += int(m.group(1))
        elif re.match(r'[0-9A-F]{5}:', l):
            if not l.startswith(('3078C', '30792')): n += 1
            prev = l
    print('  %s %6.0f' % (os.path.basename(f), n / 3))
