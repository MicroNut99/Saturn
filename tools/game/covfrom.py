#!/usr/bin/env python3
"""covfrom.py <rom folder> <blocks file> <full prefix> <out prefix> (docs/56): a coverage with the instructions of a
build's translated blocks - the blocks are the resume table read out of the build's store (one "PS:IP ..." a line) -
and the ways of <full prefix>.flow between them. Each block runs from its start, instruction after instruction, while
the instruction goes on to the next (xlat's 'seq'), the next is in <full prefix>.pcs and starts no block, to 64 at
most: xlat's own rule for a block. For the rebuilt workspace after the old one was lost: the instructions of V30's
translation exactly, the ways from new runs."""
import sys, os
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'v33'))
import xlat
rom_dir, bf, full, out = sys.argv[1:5]
rom = xlat.Rom(rom_dir)
def key(s): a, b = s.split(':'); return (int(a, 16), int(b, 16))
starts = set(key(l.split()[0]) for l in open(bf) if l.strip())
fpcs = set(key(l.strip()) for l in open(full + '.pcs') if l.strip())
pcs = set(); miss = 0
for b in sorted(starts):
    if b not in fpcs: miss += 1
    cur = b; n = 0
    while True:
        pcs.add(cur); n += 1
        d, body = xlat.translate(rom, cur[0], cur[1])
        nxt = (cur[0], d.ip)
        if d.kind != 'seq' or body is None or nxt not in fpcs or nxt in starts or n >= 64: break
        cur = nxt
def k(c): return '%04x:%04x' % c
flow = []
for l in open(full + '.flow'):
    a, b = l.split()
    if (a in ('irq', 'start') or key(a) in pcs) and key(b) in pcs: flow.append(l.strip())
open(out + '.pcs', 'w').write(''.join(k(c) + '\n' for c in sorted(pcs)))
open(out + '.flow', 'w').write('\n'.join(sorted(set(flow))) + '\n')
print('covfrom: %d blocks (%d not in the full coverage), %d instructions, %d ways' % (len(starts), miss, len(pcs), len(set(flow))))
