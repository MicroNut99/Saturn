#!/usr/bin/env python3
"""v35_prodno.py <V34 game.iso> <out game.iso> - V35 (docs/53): V34 with a product number in the disc's header
(IP.BIN offset 0x20, 10 bytes; it was blank, Jo Engine's default) and its version field V0.035. Nothing else.
A loader that keys on the product number (a per-game save, a database) had nothing to key on; the BIOS does not read it."""
import sys
iso = bytearray(open(sys.argv[1], 'rb').read())
assert iso[0:16] == b'SEGA SEGASATURN ' and iso[0x20:0x2a] == b' ' * 10 and iso[0x2a:0x30] == b'V0.001'
assert b'R-TYPE LEO V34' in iso
iso[0x20:0x2a] = b'T-RTLEO01 '
iso[0x2a:0x30] = b'V0.035'
i = iso.find(b'R-TYPE LEO V34')
while i >= 0: iso[i + 12:i + 14] = b'35'; i = iso.find(b'R-TYPE LEO V34', i + 1)
open(sys.argv[2], 'wb').write(iso)
