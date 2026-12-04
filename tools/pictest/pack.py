#!/usr/bin/env python3
# pack.py <rom folder> <capture folder> <codes.txt> <out folder> <window>... - the picture replay disc's files (docs/16):
# G.BIN, the tiles and sprites the windows use in the Saturn's 4-bit form (from the owner's ROMs: game data, never in
# the repository), and W<window>.BIN, a capture's start.bin and writes.bin turned big-endian for the SH-2.
import sys, struct, os
rom, cap, codes, out = sys.argv[1:5]; wins = sys.argv[5:]
def rd(n): return open(os.path.join(rom, n), 'rb').read()
T = [rd(n) for n in ('rtl_-c0-.ic9', 'rtl_-c1-.ic10', 'rtl_-c2-.ic11', 'rtl_-c3-.ic12')]
S = [rd(n) for n in ('rtl_-000-.ic38', 'rtl_-010-.ic39', 'rtl_-020-.ic40', 'rtl_-030-.ic41')]
tc, sc = set(), set()
for l in open(codes):
    k, v = l.split(); (tc if k == 't' else sc).add(int(v))
def tile(c):          # 8 rows of 4 bytes, the left pixel the high nibble (m92ref's decode, packed)
    b = bytearray()
    for y in range(8):
        px = [sum(((T[p][c * 8 + y] >> (7 - x)) & 1) << p for p in range(4)) for x in range(8)]
        b += bytes(px[i] << 4 | px[i + 1] for i in range(0, 8, 2))
    return b
def spr(c):           # 16 rows of 8 bytes
    b = bytearray()
    for y in range(16):
        px = []
        for x in range(16):
            byte = c * 32 + y + (16 if x >= 8 else 0); bit = 7 - (x & 7)
            px.append(sum(((S[p][byte] >> bit) & 1) << p for p in range(4)))
        b += bytes(px[i] << 4 | px[i + 1] for i in range(0, 16, 2))
    return b
tl, sl = sorted(tc), sorted(sc)
tidx = [0] * 65536; sidx = [0] * 32768
for i, c in enumerate(tl): tidx[c] = i + 1
for i, c in enumerate(sl): sidx[c] = i + 1
g = bytearray(b'RTGP') + struct.pack('>II', len(tl), len(sl))
g += struct.pack('>65536H', *tidx) + struct.pack('>32768H', *sidx)
for c in tl: g += tile(c)
for c in sl: g += spr(c)
open(os.path.join(out, 'G.BIN'), 'wb').write(g)
for w in wins:
    st = open(os.path.join(cap, w, 'start.bin'), 'rb').read()
    wr = open(os.path.join(cap, w, 'writes.bin'), 'rb').read()
    n = len(st) // 2
    b = bytearray(b'RTWN') + struct.pack('>II', n, len(wr) // 14)
    b += struct.pack('>%dH' % n, *struct.unpack('<%dH' % n, st))
    for i in range(0, len(wr), 14): b += struct.pack('>IHIHH', *struct.unpack('<IHIHH', wr[i:i + 14]))
    open(os.path.join(out, 'W%s.BIN' % w), 'wb').write(b)
print('pack: %d tiles, %d sprites, G.BIN %d bytes; %d windows' % (len(tl), len(sl), len(g), len(wins)))
