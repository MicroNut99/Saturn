#!/bin/sh
# sh_build.sh <gen.c> <out dir> - the translated code built for the SH-2 (sh-elf-gcc -m2), linked at 0x06004000 with
# sh_glue.c and the host-call stubs: <out>/gen_sh.bin (from 0x06004000) and <out>/gen_sh.sym (nm) for xcheck SH=1.
set -e
H=$(cd "$(dirname "$0")" && pwd)
SH=${SH_BIN:-/opt/toolchains/sega/sh-elf/bin}
O=$2; mkdir -p "$O"
# FUNC=1: the subroutines (xlat.py --blocks with its functions) with rt_run.c, counted (V33_ICOUNT) for xcheck SHF=1;
# COUNT2=1 counts twice (the count's own cost is the difference)
X=""; RUN=""
[ -n "$FUNC" ] && X="-DV33_ICOUNT"
[ -n "$COUNT2" ] && X="$X -DV33_COUNT2"
EP=""; case "$SH_CFLAGS" in *V33_EPAGE*) EP="--defsym _v33_e=${V33_E:-0x060f0000}";; esac
CF="-O2 -m2 -mb -DV33_SAT $X ${SH_CFLAGS:-}"
$SH/sh-elf-gcc $CF -I"$H" -c "$1" -o "$O/gen_sh.o"
$SH/sh-elf-gcc $CF -I"$H" -c "$H/sh_glue.c" -o "$O/glue_sh.o"
if [ -n "$FUNC" ]; then $SH/sh-elf-gcc $CF -I"$H" -c "$H/rt_run.c" -o "$O/run_sh.o"; RUN="$O/run_sh.o"; fi
$SH/sh-elf-as -big "$H/sh_stubs.s" -o "$O/stubs_sh.o"
$SH/sh-elf-ld -Ttext 0x06004000 -e 0x06004000 --defsym _v33_mem=${V33_AT:-0x02000000} $EP "$O/gen_sh.o" "$O/glue_sh.o" $RUN "$O/stubs_sh.o" "$($SH/sh-elf-gcc -m2 -print-libgcc-file-name)" -o "$O/gen_sh.elf"
$SH/sh-elf-objcopy -O binary -j .text -j .rodata -j .data "$O/gen_sh.elf" "$O/gen_sh.bin"   # (not .stack: it sits at 0x3fffff00)
$SH/sh-elf-nm "$O/gen_sh.elf" > "$O/gen_sh.sym"
$SH/sh-elf-size "$O/gen_sh.elf"
# (page E's array must not lie on the program: V33_EPAGE builds)
if [ -n "$EP" ]; then E=$($SH/sh-elf-nm "$O/gen_sh.elf" | awk '$3=="_end"{print $1}'); P=$($SH/sh-elf-nm "$O/gen_sh.elf" | awk '$3=="_v33_e"{print $1}')
  [ $((0x$E)) -le $((0x$P)) ] || { echo "sh_build: the program ends at $E, past page E's array at $P" >&2; exit 1; }; fi
