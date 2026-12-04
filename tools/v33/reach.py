#!/usr/bin/env python3
"""reach.py <rom folder> <traces prefix> - how much of the program the code can reach: a recursive descent with
xlat.py's decoder from the reset and interrupt vectors and every place the traces saw (<prefix>.pcs / .flow): the
next instruction, a jump's and a call's targets, the place after a call; an indirect jump or call only to the places
the traces saw it go. Prints the instructions found against the ones the traces hold (R-Type Leo Saturn, docs/05)."""
import sys
sys.path.insert(0, __import__('os').path.dirname(__import__('os').path.abspath(__file__)))
from xlat import Rom, Dec

rom = Rom(sys.argv[1]); pre = sys.argv[2]
def key(t): return tuple(int(x, 16) for x in t.split(':'))
seen_pcs = set()
for l in open(pre + '.pcs'):
    l = l.strip()
    if l: seen_pcs.add(key(l))
ind = {}
roots = set(seen_pcs)
for l in open(pre + '.flow'):
    a, b = l.split()
    roots.add(key(b))
    if a not in ('irq', 'start'): ind.setdefault(key(a), set()).add(key(b))
# the reset vector (FFFF:0000) and the interrupt vectors in ROM (0-3FF)
roots.add((0xffff, 0))
for v in range(256):
    off = rom.m[v * 4] | rom.m[v * 4 + 1] << 8; seg = rom.m[v * 4 + 2] | rom.m[v * 4 + 3] << 8
    lin = ((seg << 4) + off) & 0xfffff
    if lin < 0xa0000 and (off, seg) not in ((0xffff, 0xffff), (0, 0)): roots.add((seg, off))
found = {}; bad = 0; todo = sorted(roots)
while todo:
    k = todo.pop()
    if k in found: continue
    try:
        d = Dec(rom, k[0], k[1]); d.decode()
    except Exception as e:
        found[k] = None; bad += 1; continue
    found[k] = d
    nxt = []
    if d.kind in ('seq', 'jcc', 'call'): nxt.append((k[0], d.ip))
    if d.kind in ('jcc', 'jmp', 'call'): nxt += d.targets
    if d.kind == 'ind':
        nxt += sorted(ind.get(k, ()))
        if d.op == 0xff:          # an indirect call goes on after it
            m = rom.m[((k[0] << 4) + k[1] + (1 if d.prefix is None else 2)) & 0xfffff]
            if (m >> 3) & 7 in (2, 3): nxt.append((k[0], d.ip))
    for t in nxt:
        if ((t[0] << 4) + t[1]) & 0xfffff < 0xa0000 and t not in found: todo.append(t)
ok = sum(1 for v in found.values() if v is not None)
lin = set(((k[0] << 4) + k[1]) & 0xfffff for k, v in found.items() if v is not None)
print('reach: %d instructions reachable (%d addresses; %d not decodable), %d in the traces' % (ok, len(lin), bad, len(seen_pcs)))
if len(sys.argv) > 3:
    with open(sys.argv[3], 'w') as f:
        for k in sorted(found):
            if found[k] is not None: f.write('%04x:%04x\n' % k)
