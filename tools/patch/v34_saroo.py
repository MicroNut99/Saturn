#!/usr/bin/env python3
"""v34_saroo.py <V30 game.iso> <out game.iso> - V34 (docs/52): V30's data track with one change made in its program
(0.BIN, loaded at 0x06004000): the SCU's A-bus timing (ASR0 = 0x23301FF0) is not written on SAROO.

The build tree V30 came from is gone with the old workspace, so V30's own bytes are changed, each one checked first:
- jo_main's `mov.l r2,@r1 / mov #19,r2 / mov.l r2,@(8,r1)` (ASR0, AREF) becomes `jsr @r2 / nop / nop`; r2 is loaded
  from the literal that held 0x23301FF0, now the stub's address;
- the stub sits where the loading screen's SOUND CLOCK WRONG warning was (shown only when the SCSP's clock was off;
  both ways into it now go past it, as they did after it was shown): it writes ASR0 = 0x23301FF0 unless the BIOS's
  backup library pointer (0x06000358) is SAROO's (0x02xxxxxx, its program in CS0) AND SAROO's FPGA answers "SR"
  (0x5253) at 0x25807000 - on any other console no CS2 read is made; then AREF = 0x13 as before;
- SCREEN DIAGS off by default (V32's change): gm_opt[] = { 0,0,0,0,0,1,1,0 } at 0x06072D24 -> its 7th byte 0;
- the version on the stop report and CREDITS: V30 -> V34.
"""
import struct, sys
src, out = sys.argv[1], sys.argv[2]
iso = bytearray(open(src, 'rb').read())
SEC, BIN0, BASE = 2048, 24, 0x06004000          # 0.BIN at sector 24 (isoinfo), 454,020 bytes
def off(a): return BIN0 * SEC + a - BASE
def get16(a): return struct.unpack('>H', iso[off(a):off(a) + 2])[0]
def get32(a): return struct.unpack('>I', iso[off(a):off(a) + 4])[0]
def put16(a, old, new):
    assert get16(a) == old, (hex(a), hex(get16(a)), hex(old)); iso[off(a):off(a) + 2] = struct.pack('>H', new)
def put32(a, old, new):
    assert get32(a) == old, (hex(a), hex(get32(a)), hex(old)); iso[off(a):off(a) + 4] = struct.pack('>I', new)
assert iso[off(BASE) - 0:off(BASE) + 0] == b'' and len(iso) == 6443008, 'not V30'
STUB = 0x0605df7c
# the call
put32(0x0605dd10, 0x23301ff0, STUB)               # the literal r2 is loaded from at 0x0605db3a
put16(0x0605db42, 0x2122, 0x420b)                 # mov.l r2,@r1    -> jsr @r2
put16(0x0605db44, 0xe213, 0x0009)                 # mov #19,r2      -> nop (delay slot)
put16(0x0605db46, 0x1122, 0x0009)                 # mov.l r2,@(8,r1) -> nop (the stub writes AREF)
# the warning made unreachable
put16(0x0605de10, 0xa0b2, 0x0009)                 # bra 0x605df78 (clock out of range) -> nop: on to 0x605de14
put16(0x0605df78, 0xd634, 0xaf4c)                 # (the timeout path falls in here) -> bra 0x605de14
put16(0x0605df7a, 0xd426, 0x0009)                 #   delay slot nop
# the stub, 0x605df7c-0x605dfa3; its two long literals in the warning's own (now unused) pool
put32(0x0605e04c, 0x06071508, 0x06000358)         # L_bup  (was the warning's text)
put32(0x0605e054, 0x0607152c, 0x25807000)         # L_id   (was the blank line's text)
def pcl(at, lit): d = (lit - ((at & ~3) + 4)); assert d % 4 == 0 and 0 <= d // 4 < 256; return d // 4
def pcw(at, lit): d = (lit - (at + 4)); assert d % 2 == 0 and 0 <= d // 2 < 256; return d // 2
def br(at, to, op): d = (to - (at + 4)) // 2; assert -128 <= d < 128; return op << 8 | (d & 0xff)
stub = [
    (0x605df7c, 0xd000 | pcl(0x605df7c, 0x605e04c)),   # mov.l L_bup,r0
    (0x605df7e, 0x6002),                               # mov.l @r0,r0
    (0x605df80, 0x4029),                               # shlr16 r0
    (0x605df82, 0x4019),                               # shlr8 r0
    (0x605df84, 0x8802),                               # cmp/eq #2,r0
    (0x605df86, br(0x605df86, 0x605df92, 0x8b)),       # bf write
    (0x605df88, 0xd000 | pcl(0x605df88, 0x605e054)),   # mov.l L_id,r0
    (0x605df8a, 0x6001),                               # mov.w @r0,r0
    (0x605df8c, 0x9200 | pcw(0x605df8c, 0x605df9c)),   # mov.w L_sr,r2
    (0x605df8e, 0x3020),                               # cmp/eq r2,r0
    (0x605df90, br(0x605df90, 0x605df96, 0x89)),       # bt skip
    (0x605df92, 0xd200 | pcl(0x605df92, 0x605dfa0)),   # write: mov.l L_asr,r2
    (0x605df94, 0x2122),                               # mov.l r2,@r1   (ASR0)
    (0x605df96, 0xe213),                               # skip: mov #19,r2
    (0x605df98, 0x000b),                               # rts
    (0x605df9a, 0x1122),                               # mov.l r2,@(8,r1) (AREF, delay slot)
    (0x605df9c, 0x5253),                               # L_sr
    (0x605df9e, 0x0009),
]
for a, w in stub: iso[off(a):off(a) + 2] = struct.pack('>H', w)
iso[off(0x605dfa0):off(0x605dfa0) + 4] = struct.pack('>I', 0x23301ff0)   # L_asr (was code of the warning)
# the warning's literals and code are used nowhere else (checked: one reference each)
# SCREEN DIAGS off by default (menu.c DIAG_DEF 0, V32)
assert bytes(iso[off(0x06072d24):off(0x06072d24) + 8]) == bytes([0, 0, 0, 0, 0, 1, 1, 0])
iso[off(0x06072d2a)] = 0
# the version
n = 0
i = iso.find(b'R-TYPE LEO V30')
while i >= 0:
    iso[i + 12:i + 14] = b'34'; n += 1; i = iso.find(b'R-TYPE LEO V30', i + 1)
print('version strings changed:', n)
open(out, 'wb').write(iso)
