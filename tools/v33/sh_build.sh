#!/bin/sh
# sh_build.sh <gen.c> <out dir> - the translated code built for the SH-2 (sh-elf-gcc -m2), linked at 0x06004000 with
# sh_glue.c and the host-call stubs: <out>/gen_sh.bin (from 0x06004000) and <out>/gen_sh.sym (nm) for xcheck SH=1.
set -e
H=$(cd "$(dirname "$0")" && pwd)
SH=${SH_BIN:-/opt/toolchains/sega/sh-elf/bin}
O=$2; mkdir -p "$O"
$SH/sh-elf-gcc -O2 -m2 -mb -DV33_SAT -I"$H" -c "$1" -o "$O/gen_sh.o"
$SH/sh-elf-gcc -O2 -m2 -mb -DV33_SAT -I"$H" -c "$H/sh_glue.c" -o "$O/glue_sh.o"
$SH/sh-elf-as -big "$H/sh_stubs.s" -o "$O/stubs_sh.o"
$SH/sh-elf-ld -Ttext 0x06004000 -e 0x06004000 "$O/gen_sh.o" "$O/glue_sh.o" "$O/stubs_sh.o" "$($SH/sh-elf-gcc -m2 -print-libgcc-file-name)" -o "$O/gen_sh.elf"
$SH/sh-elf-objcopy -O binary -j .text -j .rodata -j .data "$O/gen_sh.elf" "$O/gen_sh.bin"   # (not .stack: it sits at 0x3fffff00)
$SH/sh-elf-nm "$O/gen_sh.elf" > "$O/gen_sh.sym"
$SH/sh-elf-size "$O/gen_sh.elf"
