#!/usr/bin/env python3
# pgsum.py <binary> <the store's offset in it> <the resume table's offset in the store> <its end> <the far pieces' offset> <their end>
# The sums of shgen.py --paged's store (pg.c reads a piece or a block of the resume table only with its sums right):
# each piece's header gets the two sums of its body, each 256-byte block of the table the two sums of its 31 entries.
# s1 = the longs' sum, s2 = the sum of s1 as it grows (big-endian longs, 32 bits).
import struct, sys
def sums(b):
    s1 = s2 = 0
    for (w,) in struct.iter_unpack('>I', b): s1 = (s1 + w) & 0xffffffff; s2 = (s2 + s1) & 0xffffffff
    return s1, s2
def main():
    path, at, res, res_end, far, end = [sys.argv[1]] + [int(x, 0) for x in sys.argv[2:7]]
    d = bytearray(open(path, 'rb').read())
    n = 0; big = 0; kb = []
    for o, stop in ((0, res), (far, end)):
        while o < stop:
            pid, nrel, nbody = struct.unpack_from('>HHI', d, at + o)
            assert pid == n and nbody % 4 == 0 and nbody < 0x10000 and o + 16 + nbody <= stop, 'pgsum: piece %d at %x is not a piece' % (n, o)
            struct.pack_into('>II', d, at + o + 8, *sums(d[at + o + 16:at + o + 16 + nbody]))
            big = max(big, nbody); o += 16 + nbody; n += 1
        assert o == stop
        kb.append(n)
    assert (res_end - res) % 256 == 0
    for b in range((res_end - res) // 256):
        p = at + res + b * 256
        struct.pack_into('>II', d, p + 248, *sums(d[p:p + 248]))
    open(path, 'wb').write(d)
    print('pgsum: %d pieces in the cart\'s part (%d KB), %d far (%d KB), the largest %d bytes; the resume table %d blocks' % (kb[0], res // 1024, kb[1] - kb[0], (end - far) // 1024, big, (res_end - res) // 256))
main()
