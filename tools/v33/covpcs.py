#!/usr/bin/env python3
"""covpcs.py <fifo> <out prefix> <done file> - reads tools/m1/coverage.lua's trace from a fifo (each trace window opens
it again) until <done file> exists, and writes <out>.pcs and <out>.flow as pcs.py does (R-Type Leo Saturn, docs/05).
A line: "PPPP LLLLL: disassembly" (PS, the linear address); "(interrupted at ...)" before an interrupt's first."""
import sys, os, time
fifo, out, done = sys.argv[1], sys.argv[2], sys.argv[3]
seen = set(); flow = set(); lines = 0; windows = 0
while not os.path.exists(done):
    try:
        f = open(fifo, 'r', errors='replace')
    except OSError:
        time.sleep(0.2); continue
    prev = 'start'; windows += 1
    for l in f:
        lines += 1
        if l.startswith('   (interrupted') or 'interrupted at' in l: prev = 'irq'; continue
        if len(l) < 11 or l[4] != ' ' or l[10] != ':': continue      # (the "loops for" notes)
        try: ps = int(l[0:4], 16); lin = int(l[5:10], 16)
        except ValueError: continue
        cur = (ps, (lin - (ps << 4)) & 0xffff)
        if cur not in seen: seen.add(cur)
        flow.add((prev, cur)); prev = cur
    f.close()
    if windows % 500 == 0:
        print('covpcs: %d windows, %d lines, %d addresses' % (windows, lines, len(seen)), flush=True)
def k(c): return c if isinstance(c, str) else '%04x:%04x' % c
with open(out + '.pcs', 'w') as o:
    for c in sorted(seen): o.write(k(c) + '\n')
with open(out + '.flow', 'w') as o:
    for a, b in sorted(flow, key=lambda x: (k(x[0]), k(x[1]))): o.write('%s %s\n' % (k(a), k(b)))
print('covpcs: %d windows, %d lines, %d addresses, %d transitions' % (windows, lines, len(seen), len(flow)))
