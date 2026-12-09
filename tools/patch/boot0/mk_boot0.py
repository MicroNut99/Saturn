#!/usr/bin/env python3
"""mk_boot0.py <in game.iso> <out game.iso> <work dir> (docs/54): the same disc with a small first file. The first file
(0.BIN, what the BIOS or an ODE's loader reads into 0x06004000) becomes entry.bin + reader.bin (~550 bytes: built by
build.sh here); the game's program, the first file up to now, becomes MAIN.BIN, which the reader reads from the CD
into 0x06004000 and jumps to. The boot header (IP.BIN, the first 16 sectors) is kept as it is."""
import os, re, struct, subprocess, sys
src, out, wd = sys.argv[1:4]
here = os.path.dirname(os.path.abspath(__file__))
iso = open(src, 'rb').read()
fs = os.path.join(wd, 'cd'); os.makedirs(fs, exist_ok=True)
names = []
for line in subprocess.run(['isoinfo', '-l', '-i', src], capture_output=True, text=True).stdout.splitlines():
    m = re.search(r'\]\s+(\S+);1\s*$', line)
    if m: names.append(m.group(1))
assert names[0] == '0.BIN' and 'MAIN.BIN' not in names, names
for n in names:
    data = subprocess.run(['isoinfo', '-i', src, '-x', '/%s;1' % n], capture_output=True).stdout
    open(os.path.join(fs, 'MAIN.BIN' if n == '0.BIN' else n), 'wb').write(data)
open(os.path.join(wd, 'ip.bin'), 'wb').write(iso[:16 * 2048])
entry = bytearray(open(os.path.join(here, 'entry.bin'), 'rb').read())
reader = bytearray(open(os.path.join(here, 'reader.bin'), 'rb').read())
reader += b'\0' * (-len(reader) % 4)
i = entry.find(struct.pack('>I', 0x51E51E51)); entry[i:i + 4] = struct.pack('>I', len(reader) // 4)
def build(fad, size):
    r = bytearray(reader)
    for magic, v in ((0xFADFAD01, fad), (0x512E5120, size)):
        k = r.find(struct.pack('>I', magic)) if magic in (0xFADFAD01, 0x512E5120) and r.find(struct.pack('>I', magic)) >= 0 else None
        if k is None: k = r.find(struct.pack('>I', MAGIC_DONE[magic]))
        r[k:k + 4] = struct.pack('>I', v)
    open(os.path.join(fs, '0.BIN'), 'wb').write(bytes(entry + r))
    subprocess.run(['mkisofs', '-quiet', '-sysid', 'SEGA SATURN', '-volid', 'SaturnApp', '-volset', 'SaturnApp',
                    '-publisher', 'SEGA ENTERPRISES, LTD.', '-preparer', 'SEGA ENTERPRISES, LTD.', '-appid', 'SaturnApp',
                    '-abstract', './cd/ABS.TXT', '-copyright', './cd/CPY.TXT', '-biblio', './cd/BIB.TXT',
                    '-generic-boot', os.path.join(wd, 'ip.bin'), '-full-iso9660-filenames', '-o', out, fs], check=True)
MAGIC_DONE = {}
build(0xFADFAD01, 0x512E5120)
lst = subprocess.run(['isoinfo', '-l', '-i', out], capture_output=True, text=True).stdout
m = re.search(r'\[\s*(\d+)\s+\d+\]\s+MAIN\.BIN', lst); lba = int(m.group(1))
size = os.path.getsize(os.path.join(fs, 'MAIN.BIN'))
build(lba + 150, size)
lst2 = subprocess.run(['isoinfo', '-l', '-i', out], capture_output=True, text=True).stdout
assert lst2 == lst, 'the layout moved'
first = subprocess.run(['isoinfo', '-l', '-i', out], capture_output=True, text=True).stdout
print(first); print('MAIN.BIN at LBA', lba, 'FAD', lba + 150, 'bytes', size)
