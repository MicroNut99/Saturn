#!/usr/bin/env python3
"""pack_game.py <rom folder> <gfxuse.txt> <out folder> - the game disc's data files, from the owner's ROM set (game
data: they go to the work folder and the kit, never into the repository). R-Type Leo Saturn, docs/18.

  PRG.BIN  the V33's program ROM as the Saturn keeps the V33's memory (rt.h V33_SAT: each 16-bit word's two bytes
           swapped, so an even word is one big-endian load): 0x00000-0xBFFFF, then the 16 reset bytes (0xFFFF0) -
           loaded to v33_mem (the low work RAM) at 0 and 0xFFFF0.
  G.BIN    the graphics the whole game uses (gfxuse.txt, tools/pic/gfxuse.lua), satconv's pack (satconv.h) - RTG2:
           the tile codes' bitmap and ranks, the tiles in code order, the packed sprites (the cart); G2.BIN the sprite
           codes' bitmap, ranks, each code's sprite and the sprites' offsets (VDP2 VRAM 0x65000). Older notes:
             "RTGZ", tiles n, sprites n, sprite data bytes;
             tidx[65536] (u16: a tile code's place + 1, 0 = blank / not used), sidx[32768] (the same for sprites);
             the tiles (32 bytes each, distinct ones once);
             the sprites' offsets (u32 each, into the data), the data: each 16 x 16 cell as four 32-byte quarters, a
             quarter = a 32-bit mask of its non-zero bytes, then those bytes (padded to 4).
"""
import os, struct, sys

rom, use, out = sys.argv[1:4]
def rd(n): return open(os.path.join(rom, n), 'rb').read()

# PRG.BIN
h0, l0, h1, l1 = rd('rtl_-h0-c.ic28'), rd('rtl_-l0-c.ic25'), rd('rtl_-h1-.ic27'), rd('rtl_-l1-.ic26')
m = bytearray(b'\xff' * 0x100000)
m[0:0x80000:2] = l0; m[1:0x80000:2] = h0; m[0x80000:0xc0000:2] = l1; m[0x80001:0xc0000:2] = h1
m[0xffff0:0x100000] = m[0x7fff0:0x80000]
sw = bytearray(len(m)); sw[0::2] = m[1::2]; sw[1::2] = m[0::2]      # (the byte at a is at a ^ 1)
open(os.path.join(out, 'PRG.BIN'), 'wb').write(bytes(sw[:0xc0000]) + bytes(sw[0xffff0:0x100000]))

# G.BIN
T = [rd(n) for n in ('rtl_-c0-.ic9', 'rtl_-c1-.ic10', 'rtl_-c2-.ic11', 'rtl_-c3-.ic12')]
S = [rd(n) for n in ('rtl_-000-.ic38', 'rtl_-010-.ic39', 'rtl_-020-.ic40', 'rtl_-030-.ic41')]
def tile(c):          # 8 rows of 4 bytes, the left pixel the high nibble (m92ref's decode)
    b = bytearray()
    for y in range(8):
        px = [sum(((T[p][c * 8 + y] >> (7 - x)) & 1) << p for p in range(4)) for x in range(8)]
        b += bytes(px[i] << 4 | px[i + 1] for i in range(0, 8, 2))
    return bytes(b)
def spr(c):           # 16 rows of 8 bytes
    b = bytearray()
    for y in range(16):
        px = []
        for x in range(16):
            byte = c * 32 + y + (16 if x >= 8 else 0); bit = 7 - (x & 7)
            px.append(sum(((S[p][byte] >> bit) & 1) << p for p in range(4)))
        b += bytes(px[i] << 4 | px[i + 1] for i in range(0, 16, 2))
    return bytes(b)
def zpack(x):
    o = bytearray()
    for q in range(0, 128, 32):
        ch = x[q:q + 32]; mk = 0; nz = bytearray()
        for i, v in enumerate(ch):
            if v: mk |= 1 << (31 - i); nz.append(v)
        while len(nz) % 4: nz.append(0)
        o += struct.pack('>I', mk) + nz
    return bytes(o)
tc, sc = set(), set()
for l in open(use):
    k, c = l.split()[:2]; (tc if k == 't' else sc).add(int(c))
# (RTG2, docs/22: the codes the game uses by a bitmap and the count of set bits before each 32 - the direct tables of
# 65,536 / 32,768 entries no longer fit in the cart with the intro's and the attract mode's graphics)
def bitmap(codes, n):
    bm = [0] * (n // 32); rk = [0] * (n // 32)
    for c in codes: bm[c >> 5] |= 1 << (31 - (c & 31))
    s = 0
    for i in range(n // 32): rk[i] = s; s += bin(bm[i]).count('1')
    return bm, rk
tcodes = sorted(c for c in tc if any(tile(c)))
tbm, trk = bitmap(tcodes, 65536)
# (G.BIN's room in the cart: sat/game.h's GM_G_END - GM_G_AT, read from it - docs/37)
import re
_gh = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'sat', 'game.h')).read()
CART = int(re.search(r'#define GM_G_END (0x[0-9A-Fa-f]+)', _gh).group(1), 16) - int(re.search(r'#define GM_G_AT (0x[0-9A-Fa-f]+)', _gh).group(1), 16)
G3_MAX = 0x10000                                         # (the overflow's room: VDP2 VRAM 0x30000-0x3FFFF, game.h)
SPR_AT = 16 + 8192 + 4096 + 32 * len(tcodes)
tiles = [tile(c) for c in tcodes]                        # (in code order: the rank is the tile; no sharing)
scodes = []; smap = []; soff = []; sdata = bytearray(); sseen = {}
for c in sorted(sc):
    x = spr(c)
    if not any(x): continue
    if x not in sseen:
        z = zpack(x)
        # (no packed sprite across the cart's end: the rest goes to G3.BIN, VDP2 VRAM - docs/25)
        a = SPR_AT + len(sdata)
        if a < CART and a + len(z) > CART: sdata += bytes(CART - a)
        sseen[x] = len(soff); soff.append(len(sdata)); sdata += z
    scodes.append(c); smap.append(sseen[x])
sbm, srk = bitmap(scodes, 32768)
g = bytearray(b'RTG2') + struct.pack('>III', len(tiles), len(soff), len(sdata))
g += struct.pack('>2048I', *tbm) + struct.pack('>2048H', *trk)
for x in tiles: g += x
g += sdata
g2 = bytearray(struct.pack('>1024I', *sbm) + struct.pack('>1024H', *srk) + struct.pack('>%dH' % len(smap), *smap))
while len(g2) & 3: g2 += b'\0'
g2 += struct.pack('>%dI' % len(soff), *soff)
assert len(g2) <= 0x80000 - 0x65000, 'G2.BIN past VDP2 VRAM: %d' % len(g2)
g3 = g[CART:]; g = g[:CART]
assert len(g3) <= G3_MAX, 'G3.BIN past its room: %d' % len(g3)
open(os.path.join(out, 'G.BIN'), 'wb').write(g)
if g3: open(os.path.join(out, 'G3.BIN'), 'wb').write(g3)
elif os.path.exists(os.path.join(out, 'G3.BIN')): os.remove(os.path.join(out, 'G3.BIN'))
open(os.path.join(out, 'G2.BIN'), 'wb').write(g2)
# (G4.BIN, docs/39: a byte a tile and a byte a packed sprite, the sum of its bytes modulo 256 - satconv holds a new
# cell's source against it. VDP2 VRAM after G3.BIN's bytes, with it in 64 KB: the tiles' sums, padded to 4, the sprites')
def unz(z):
    o = bytearray(); i = 0
    for q in range(4):
        mk = struct.unpack('>I', z[i:i + 4])[0]; i += 4; n = bin(mk).count('1'); o += z[i:i + n]; i += (n + 3) & ~3
    return o
g4 = bytearray(sum(x) & 255 for x in tiles)
while len(g4) & 3: g4 += b'\0'
g4 += bytes(sum(unz(sdata[o:o + 144])) & 255 for o in soff)
assert ((len(g3) + 3) & ~3) + len(g4) <= G3_MAX, 'G3.BIN and G4.BIN past their room: %d + %d' % (len(g3), len(g4))
open(os.path.join(out, 'G4.BIN'), 'wb').write(g4)
print('pack_game: G4.BIN %d bytes' % len(g4))
print('pack_game: PRG.BIN %d bytes; G.BIN %d bytes (%d tiles, %d sprite codes, %d sprites in %d bytes); G2.BIN %d bytes; G3.BIN %d bytes' % (0xc0010, len(g), len(tiles), len(scodes), len(soff), len(sdata), len(g2), len(g3)))
