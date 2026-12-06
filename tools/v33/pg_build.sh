#!/bin/sh
# pg_build.sh <rom folder> <trace prefix> <out dir> <core list> - shgen_build.sh with the functions outside <core list>
# as pieces of a store (shgen.py --paged, pg.c; docs/35), the store in the same binary: for xcheck SHF=<out>, which
# then checks the paged code against MAME. PG_CACHE_KB: the cache (96: far too small on purpose - it is gone through
# all the time). PG_FAR=<list>: these pieces in the store's far part. SHGEN_ARGS: more of shgen.py's options.
set -e
H=$(cd "$(dirname "$0")" && pwd)
SH=${SH_BIN:-/opt/toolchains/sega/sh-elf/bin}
O=$3; mkdir -p "$O"
python3 "$H/shgen.py" "$1" "$O/gen" "$2" --idle ${SHGEN_IDLE:-3000:078c} --ss e000 $([ -n "$SHGEN_GAME" ] || echo --count) --exit-dead --no-iret-entries --hot "$4" --paged ${PG_FAR:+--far $PG_FAR} ${SHGEN_ARGS:-}
CF="-O2 -m2 -mb -DV33_SAT -DV33_ICOUNT -DV33_CSTATE -DV33_PAGED -DV33_UNWIND_SYM -DV33_NO_BLK -DPG_CACHE_KB=${PG_CACHE_KB:-96} -DPG_FATAL(why,a)=pg_die(why,a) ${SH_CFLAGS:-}"
case "$CF" in *V33_EPAGE*) EP="--defsym _v33_e=${V33_E:-0x060f0000} --defsym _gen_ssb=_v33_e --defsym _gen_sbk=_v33_mem-_v33_e";; *) EP="--defsym _gen_ssb=_v33_mem+0xe0000 --defsym _gen_sbk=-0xe0000";; esac
$SH/sh-elf-gcc $CF -I"$H" -c "$O/gen_c.c" -o "$O/gen_c.o"
$SH/sh-elf-as -big "$O/gen.s" -o "$O/gen_s.o"
$SH/sh-elf-as -big "$H/shgen_rt.s" -o "$O/rt_s.o"
$SH/sh-elf-as -big "$H/pg_s.s" -o "$O/pg_s.o"
for f in shgen_rt sh_glue rt_run pg; do $SH/sh-elf-gcc $CF -I"$H" -c "$H/$f.c" -o "$O/$f.o"; done
$SH/sh-elf-as -big "$H/sh_stubs.s" -o "$O/stubs_sh.o"
$SH/sh-elf-ld -Ttext 0x06004000 -e 0x06004000 --defsym _v33_mem=${V33_AT:-0x02000000} --defsym _v33_unwind=_v33+82 --defsym _v33_icount=_v33+100 --defsym _v33_stop_at=_v33+104 --defsym _v33_irq_at=_v33+108 --defsym _v33_icount2=_v33+112 --defsym _v33_stop_at2=_v33+116 $EP "$O/gen_c.o" "$O/gen_s.o" "$O/rt_s.o" "$O/pg_s.o" "$O/shgen_rt.o" "$O/sh_glue.o" "$O/rt_run.o" "$O/pg.o" "$O/stubs_sh.o" "$($SH/sh-elf-gcc -m2 -print-libgcc-file-name)" -o "$O/gen_sh.elf"
$SH/sh-elf-objcopy -O binary -j .text -j .rodata -j .data -j .pg.code -j .pg.far "$O/gen_sh.elf" "$O/gen_sh.bin"
$SH/sh-elf-nm "$O/gen_sh.elf" > "$O/gen_sh.sym"
sy() { echo $((0x$(grep " $1\$" "$O/gen_sh.sym" | cut -d' ' -f1))); }
S0=$(sy _pg_store)
python3 "$H/pgsum.py" "$O/gen_sh.bin" $(( S0 - 0x06004000 )) $(( $(sy _pg_res) - S0 )) $(( $(sy _pg_res_end) - S0 )) $(( $(sy _pg_far) - S0 )) $(( $(sy _pg_end) - S0 ))
$SH/sh-elf-size -A "$O/gen_sh.elf" | grep -E "text|rodata|data|bss|pg"
