#!/usr/bin/env python3
# covmerge.py <new prefix> <prefix> <prefix>... (docs/37): the coverages together - every instruction and every way of
# each (.pcs, .flow). For MAME's own traces of more plays (tools/m1/coverage.lua): they hold the jumps through tables
# that covadd.py's runs on the PC host's fallback cannot see.
import sys
new, src = sys.argv[1], sys.argv[2:]
pcs, flow = set(), set()
for p in src:
    pcs |= set(l.strip() for l in open(p + '.pcs') if l.strip()); flow |= set(l.strip() for l in open(p + '.flow') if l.strip())
open(new + '.pcs', 'w').write('\n'.join(sorted(pcs)) + '\n'); open(new + '.flow', 'w').write('\n'.join(sorted(flow)) + '\n')
print('covmerge: %d instructions, %d ways' % (len(pcs), len(flow)))
