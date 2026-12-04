#!/usr/bin/env python3
"""place.py <gen_sat.o> <hot list file or ""> <objcopy> - moves the translated functions' sections (-ffunction-sections:
.text.F_xxx) to Jo Engine's low work RAM section (JO_LOW_WORK_RAM.F_xxx), except the ones named in the hot list
(one name a line): those stay in RAM-H. (docs/07)"""
import sys, subprocess, re
o, hot, objcopy = sys.argv[1], sys.argv[2], sys.argv[3]
keep = set(l.split()[-1].lstrip('_') for l in open(hot)) if hot else set()
secs = re.findall(r'\s\d+\s+(\.text\.\S+)', subprocess.run(['/opt/toolchains/sega/sh-elf/bin/sh-elf-objdump', '-h', o], capture_output=True, text=True).stdout)
args = []; moved = 0
for s in secs:
    fn = s[len('.text.'):]
    if fn in keep: continue
    args += ['--rename-section', '%s=JO_LOW_WORK_RAM.%s' % (s, fn)]; moved += 1
for i in range(0, len(args), 400):
    subprocess.run([objcopy] + args[i:i + 400] + [o], check=True)
print('place.py: %d functions in RAM-H, %d in the low work RAM' % (len(secs) - moved, moved))
