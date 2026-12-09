#!/bin/sh
# build.sh <Jo Engine's LINUX compiler folder> - entry.bin + reader.bin (docs/54), with the owner's sh-none-elf gcc 8.2.0
set -e
J=$1; H=$(cd "$(dirname "$0")" && pwd); cd "$H"
G=$J/bin/sh-none-elf-gcc-8.2.0; L=$J/sh-none-elf/bin/ld; C=$J/bin/sh-none-elf-objcopy
export PATH=$J/sh-none-elf/bin:$PATH
$G -m2 -mb -O2 -ffreestanding -nostdlib -fno-builtin -c reader.c -o /tmp/reader.$$.o
$G -m2 -mb -c start.c -o /tmp/start.$$.o
$G -m2 -mb -c entry.S -o /tmp/entry.$$.o
$L -T reader.ld /tmp/start.$$.o /tmp/reader.$$.o -o /tmp/reader.$$.elf
$C -O binary /tmp/reader.$$.elf reader.bin
$L -Ttext=0x06004000 -e _entry /tmp/entry.$$.o -o /tmp/entry.$$.elf
$C -O binary -j .text /tmp/entry.$$.elf entry.bin
rm -f /tmp/*.$$.o /tmp/*.$$.elf
ls -la entry.bin reader.bin
