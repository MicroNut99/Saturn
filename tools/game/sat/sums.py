#!/usr/bin/env python3
# sums.py <PRG.BIN> <COLD.BIN> <G.BIN> <SUMS.BIN> (docs/31): the sums the game's loader holds its memory against - for
# the V33's ROM (PRG.BIN's first 0xC0000 bytes), COLD.BIN and G.BIN, each 64 KB's big-endian longwords added up (a last
# part word left out), a big-endian longword a block, in that order: main.c's gm_mem_check().
import sys, struct
out = b''
for path, cut in ((sys.argv[1], 0xC0000), (sys.argv[2], None), (sys.argv[3], None)):
    d = open(path, 'rb').read()
    if cut: d = d[:cut]
    for o in range(0, len(d), 0x10000):
        b = d[o:o + 0x10000]; n = len(b) // 4
        out += struct.pack('>I', sum(struct.unpack('>%dI' % n, b[:4 * n])) & 0xffffffff)
open(sys.argv[4], 'wb').write(out)
