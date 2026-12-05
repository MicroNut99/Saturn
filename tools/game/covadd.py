#!/usr/bin/env python3
# covadd.py <old prefix> <new prefix> <threshold> <fb counts...> -- <cov prefixes...> (docs/29): the coverage plus the
# instructions the fallback ran <threshold> times or more in any log (ghost FBCOUNT), with the ways they went on (COVOUT)
import sys
old, new, th = sys.argv[1], sys.argv[2], int(sys.argv[3]); r = sys.argv[4:]; i = r.index('--'); fbs, covs = r[:i], r[i + 1:]
pcs = set(l.strip() for l in open(old + '.pcs') if l.strip()); flow = set(l.strip() for l in open(old + '.flow') if l.strip())
add = set()
for f in fbs:
    for l in open(f):
        a, c = l.split()
        if int(c) >= th and a not in pcs: add.add(a)
allp = pcs | add
for c in covs:
    for l in open(c + '.flow'):
        a, b = l.split()
        if (a in add or b in add) and a in allp and b in allp: flow.add(a + ' ' + b)
open(new + '.pcs', 'w').write('\n'.join(sorted(allp)) + '\n'); open(new + '.flow', 'w').write('\n'.join(sorted(flow)) + '\n')
print('covadd: %d instructions added (%d in all), %d ways' % (len(add), len(allp), len(flow)))
