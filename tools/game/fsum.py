#!/usr/bin/env python3
"""fsum.py <COLD.BIN> <G.BIN> <address> <sum> <xor> [...] (docs/33): the stop report's second page lists the cart's
4 KB blocks that are no longer as loaded - each block's address, its sum now less its sum as loaded, and the xor of
its xor now with its xor as loaded (longs, big-endian). If one long changed in a block, old + sum = new and
old ^ new = xor: this finds the longs of the build's own files that fit, with the new value. Several longs changed:
no single one fits, and it says so.

COLD.BIN is loaded at 0x02400000, G.BIN at game.h's GM_G_AT (0x025BE000)."""
import struct, sys
cold, g = open(sys.argv[1], 'rb').read(), open(sys.argv[2], 'rb').read()
import os, re
COLD_AT = 0x02400000; G_AT = int(re.search(r"#define GM_G_AT (0x[0-9A-Fa-f]+)", open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "sat", "game.h")).read()).group(1), 16)   # (game.h's, read from it)
def block(a):
    for base, d in ((COLD_AT, cold), (G_AT, g)):
        if base <= a < base + len(d):
            b = d[a - base:a - base + 0x1000]; b += b'\0' * (-len(b) % 4)
            return struct.unpack('>%dI' % (len(b) // 4), b)
    return None
args = sys.argv[3:]
for i in range(0, len(args) - 2, 3):
    a, ds, dx = (int(v, 16) for v in args[i:i + 3])
    b = block(a)
    if b is None: print('%08x: not in COLD.BIN or G.BIN' % a); continue
    hits = [(k, old, (old + ds) & 0xffffffff) for k, old in enumerate(b) if (old ^ ((old + ds) & 0xffffffff)) == dx]
    where = 'COLD.BIN + 0x%x' % (a - COLD_AT) if a < G_AT else 'G.BIN + 0x%x' % (a - G_AT)
    if not hits: print('%08x (%s): no single long fits sum %08x xor %08x - more than one long changed' % (a, where, ds, dx))
    for k, old, new in hits:
        print('%08x (%s): the long at %08x was %08x, is %08x%s' % (a, where, a + 4 * k, old, new, '' if len(hits) == 1 else '   (one of %d that fit)' % len(hits)))
