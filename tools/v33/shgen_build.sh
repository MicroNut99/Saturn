#!/bin/sh
# shgen_build.sh <rom folder> <trace prefix> <out dir> - shgen.py's SH-2 code (docs/12) built as sh_build.sh's FUNC
# build: <out>/gen_sh.bin, .sym, .elf for xcheck SHF=<out>. SHGEN_ARGS: more of shgen.py's options.
set -e
H=$(cd "$(dirname "$0")" && pwd)
SH=${SH_BIN:-/opt/toolchains/sega/sh-elf/bin}
O=$3; mkdir -p "$O"
python3 "$H/shgen.py" "$1" "$O/gen" "$2" --idle ${SHGEN_IDLE:-3000:078c} --ss e000 $([ -n "$SHGEN_GAME" ] || echo --count) --exit-dead ${SHGEN_ARGS:-}
CF="-O2 -m2 -mb -DV33_SAT -DV33_ICOUNT -DV33_CSTATE ${SH_CFLAGS:-}"
# (page E: in the 1 MB block, or with SH_CFLAGS=-DV33_EPAGE an array of its own in RAM-H at V33_E)
case "$CF" in *V33_EPAGE*) EP="--defsym _v33_e=${V33_E:-0x060f0000} --defsym _gen_ssb=_v33_e --defsym _gen_sbk=_v33_mem-_v33_e";; *) EP="--defsym _gen_ssb=_v33_mem+0xe0000 --defsym _gen_sbk=-0xe0000";; esac
$SH/sh-elf-gcc $CF -I"$H" -c "$O/gen_c.c" -o "$O/gen_c.o"
$SH/sh-elf-as -big "$O/gen.s" -o "$O/gen_s.o"
$SH/sh-elf-as -big "$H/shgen_rt.s" -o "$O/rt_s.o"
$SH/sh-elf-gcc $CF -I"$H" -c "$H/shgen_rt.c" -o "$O/rt_c.o"
$SH/sh-elf-gcc $CF -I"$H" -c "$H/sh_glue.c" -o "$O/glue_sh.o"
$SH/sh-elf-gcc $CF -I"$H" -c "$H/rt_run.c" -o "$O/run_sh.o"
$SH/sh-elf-as -big "$H/sh_stubs.s" -o "$O/stubs_sh.o"
$SH/sh-elf-ld -Ttext 0x06004000 -e 0x06004000 --defsym _v33_mem=${V33_AT:-0x02000000} --defsym _v33_icount=_v33+100 --defsym _v33_stop_at=_v33+104 --defsym _v33_irq_at=_v33+108 --defsym _v33_icount2=_v33+112 --defsym _v33_stop_at2=_v33+116 $EP "$O/gen_c.o" "$O/gen_s.o" "$O/rt_s.o" "$O/rt_c.o" "$O/glue_sh.o" "$O/run_sh.o" "$O/stubs_sh.o" "$($SH/sh-elf-gcc -m2 -print-libgcc-file-name)" -o "$O/gen_sh.elf"
$SH/sh-elf-objcopy -O binary -j .text -j .rodata -j .data "$O/gen_sh.elf" "$O/gen_sh.bin"
$SH/sh-elf-nm "$O/gen_sh.elf" > "$O/gen_sh.sym"
$SH/sh-elf-size "$O/gen_sh.elf"
