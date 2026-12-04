#!/usr/bin/env python3
"""prof.py <prof.txt> <game.elf> [n] - ymir_run YMIR_PROF's counts of the master's instructions, by function (the
nearest symbol below each address) and by memory (docs/22)."""
import sys, subprocess, bisect, collections
prof, elf = sys.argv[1:3]; N = int(sys.argv[3]) if len(sys.argv) > 3 else 30
nm = subprocess.run(['/opt/toolchains/sega/sh-elf/bin/sh-elf-nm', '-n', elf], capture_output=True, text=True).stdout
syms = []
for l in nm.splitlines():
    p = l.split()
    if len(p) == 3 and p[1] in 'tTwW' and not p[2].startswith(('L_', '.L', 'A_', 'B_')): syms.append((int(p[0], 16), p[2]))
syms.sort(); addrs = [a for a, _ in syms]
by = collections.Counter(); reg = collections.Counter(); tot = 0
for l in open(prof):
    a, n = l.split(); a = int(a, 16); n = int(n); tot += n
    i = bisect.bisect_right(addrs, a & 0x0fffffff) - 1
    by[syms[i][1] if i >= 0 else '?'] += n
    r = (a >> 20) & 0xff
    reg['RAM-H' if a & 0x0ff00000 == 0x06000000 else 'cart' if 0x02000000 <= (a & 0x0fffffff) < 0x05000000 else 'RAM-L' if (a & 0x0fffffff) < 0x00300000 and (a & 0x0fffffff) >= 0x00200000 else 'BIOS/other'] += n
print('instructions %d' % tot)
for k, v in reg.most_common(): print('  %-10s %5.1f %%' % (k, 100.0 * v / tot))
for k, v in by.most_common(N): print('%7.2f %%  %s' % (100.0 * v / tot, k))
