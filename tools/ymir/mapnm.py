#!/usr/bin/env python3
# mapnm.py -S <dir>/game.elf : an "nm -S" listing from <dir>/game.map (a kit kept without its elf)
import sys, re, os
m = open(os.path.join(os.path.dirname(sys.argv[2]), 'game.map')).read()
sy = sorted(set((int(a, 16), n) for a, n in re.findall(r'^\s+0x0*([0-9a-f]{8})\s+([A-Za-z_][A-Za-z0-9_]*)\s*$', m, re.M)))
for i, (a, n) in enumerate(sy):
    nx = sy[i + 1][0] if i + 1 < len(sy) else a + 4
    print('%08x %08x B _%s' % (a, max(4, min(nx - a, 0x10000)), n))
