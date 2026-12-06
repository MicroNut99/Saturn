#!/bin/sh
# build.sh <Jo Engine folder> <rom folder> <trace prefix> <data folder> [hot list] - the game disc (out/game.cue/.bin):
# the translated program (shgen.py's game build of <trace prefix>.pcs / .flow; the functions in [hot list] in RAM-H, the
# rest in the cart), this folder's C, and the data files of pack_game.py (PRG.BIN, G.BIN) and pack_snd.py (SND.BIN) from
# <data folder>; TRACKS=<folder>: its Track02.wav-Track11.wav as the disc's audio tracks 2-11 (the songs, snd.c). The disc
# and the data are game data: never committed.
set -e
H=$(cd "$(dirname "$0")" && pwd); J=$(cd "$1" && pwd); V=$(cd "$H/../../v33" && pwd); P=$(cd "$H/../../pic" && pwd); G=$(cd "$H/.." && pwd)
O=$H/out; rm -rf $O; mkdir -p $O/cd
cp $H/*.c $H/*.h $H/makefile $H/conv.sh $H/sums.py $G/m92m.c $G/m92m.h $P/satconv.c $P/satconv.h $O/
cp "$4"/PRG.BIN "$4"/G.BIN "$4"/G2.BIN $O/cd/
rm -f $O/cd/G3.BIN; if [ -f "$4"/G3.BIN ]; then cp "$4"/G3.BIN $O/cd/; fi
rm -f $O/cd/LOAD.BIN; if [ -f "$4"/LOAD.BIN ]; then cp "$4"/LOAD.BIN $O/cd/; fi   # (the loading picture: pack_load.py, docs/30)
[ -f "$4"/SND.BIN ] && cp "$4"/SND.BIN $O/cd/   # (the effects, tools/snd/pack_snd.py)
CC=$J/Compiler/LINUX/bin/sh-none-elf-gcc-8.2.0
SB=${SH_BIN:-/opt/toolchains/sega/sh-elf/bin}
# VSITES=<list>: the instructions that write the M92's VRAM (rtwork/vsites/all.txt, from MAME's runs): their writes are
# counted and the slave reads only the map rows written (docs/27); without it, every row is read
[ -n "${VSITES:-}" ] && EXTRA="${EXTRA:-} -DGM_VGEN -DV33_VGEN" && export EXTRA
# PSITES=<list>: the instructions that write the palette (rtwork/vsites/psites.txt): the colours sent only when written (docs/28)
[ -n "${PSITES:-}" ] && EXTRA="${EXTRA:-} -DGM_PGEN" && export EXTRA
F="-O2 -m2 -ffreestanding -DV33_SAT -DV33_NO_BLK -DV33_EPAGE -DV33_SS_CONST=0xe000 -DV33_HBITS=13 -DV33_HRES_BITS=15 -DV33_HRES_AT=0x25E20000 -I$V ${VSITES:+-DV33_VGEN}"
# the translated program (the C part of its runtime and its tables to the cart: they are read when code is entered
# from the dispatcher, seldom), MAME's core in C (the fallback: to the cart too)
python3 $V/shgen.py "$2" $O/gen "$3" --idle 3000:078c,3000:070c --ss e000 --exit-dead ${5:+--hot $5} ${VSITES:+--vsites $VSITES} ${PSITES:+--psites $PSITES} ${OPEN:+--open $OPEN} > $O/shgen.log
python3 $V/nec_c.py $O/v33c.c
$CC $F -c $O/gen_c.c -o $O/g_c.o
$CC $F -c $V/shgen_rt.c -o $O/g_rc.o
$CC $F -DV33_IRQ_DONE=gm_irq_done -c $V/rt_run.c -o $O/g_run.o
$CC -O2 -m2 -ffreestanding -std=gnu99 -Wno-unused-function -I$V -c $O/v33c.c -o $O/g_nec.o
$SB/sh-elf-as -big $O/gen.s -o $O/g_s.o
$SB/sh-elf-objcopy --rename-section .text.cold=.cold.code --rename-section .text.res=.cold.res $O/g_s.o
$SB/sh-elf-as -big $V/shgen_rt.s -o $O/g_rs.o
$SB/sh-elf-objcopy --rename-section .rodata=.cold.tab,alloc,load,readonly,data,contents $O/g_c.o
$SB/sh-elf-objcopy --rename-section .text=.cold.nec --rename-section .rodata=.cold.necr,alloc,load,readonly,data,contents $O/g_nec.o
$SB/sh-elf-ld -r $O/g_c.o $O/g_rc.o $O/g_run.o $O/g_nec.o $O/g_s.o $O/g_rs.o -o $O/gen_sat.o
# the link script: Jo's, with the cart's section (.cold.*: the cold code, the resume entries, the tables, MAME's core)
# (docs/33: the master's stack 8 KB, not 16 - 0x060FDC00, main.c GM_STACK_LOW: RAM-H is the fast memory)
sed -e 's|^    /DISCARD/ :|    .cold 0x02400000 : { *(.cold.*) }\n    /DISCARD/ :|' -e 's|0x060FBC00|0x060FDC00|g' $J/Compiler/COMMON/jo.linker > $O/game.linker
cd $O && REAL_CONV=$J/Compiler/LINUX/bin/sh-none-elf-objcopy make LDFILE=$O/game.linker CONV="sh $O/conv.sh" JO_ENGINE_SRC_DIR=$J/jo_engine COMPILER_DIR=$J/Compiler V33_DIR=$V PIC_DIR=$P JO_GLOBAL_MEMORY_SIZE_FOR_MALLOC=${HEAP:-65536} ${TRACKS:+JO_CD_AUDIO_DIR=$TRACKS}
