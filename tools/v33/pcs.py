#!/usr/bin/env python3
"""pcs.py - the instruction addresses (PS:IP) in MAME traces (capture.lua's trace.txt), merged, and how each was
reached (the instruction before it, or an interrupt): the lists xlat.py translates and cuts into blocks.
   pcs.py <out prefix> <trace.txt>...   -> <out>.pcs (PS:IP a line), <out>.flow ("prev cur" a line; prev "irq")"""
import sys, re
seen = set(); flow = set()
for f in sys.argv[2:]:
    prev = None
    for l in open(f):
        if 'interrupted at' in l: prev = 'irq'; continue
        p = l.split()
        if len(p) >= 14 and re.match(r'^[0-9A-F]{5}:$', p[13]):
            ps = int(p[11], 16); lin = int(p[13][:-1], 16)
            cur = '%04x:%04x' % (ps, (lin - (ps << 4)) & 0xffff)
            seen.add(cur)
            flow.add((prev or 'start', cur))
            prev = cur
o = open(sys.argv[1] + '.pcs', 'w')
for c in sorted(seen): o.write(c + '\n')
o = open(sys.argv[1] + '.flow', 'w')
for a, b in sorted(flow): o.write('%s %s\n' % (a, b))
print('pcs: %d addresses, %d transitions' % (len(seen), len(flow)))
