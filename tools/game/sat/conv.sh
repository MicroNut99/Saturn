#!/bin/sh
# conv.sh - objcopy for Jo Engine's makefile (CONV=): the program file without the cart's section (.cold, linked at
# 0x02400000), which goes to cd/COLD.BIN instead. REAL_CONV: the real objcopy.
case "$*" in
*"-O binary"*.elf*) for a in "$@"; do case "$a" in *.elf) E=$a;; esac; done
	"$REAL_CONV" -O binary -j .cold "$E" store.bin
	# (the store's sums: each piece's and each block's of the resume table - pg.c reads nothing without them right,
	# docs/35; then its two parts: COLD.BIN for the cart, COLD2.BIN - the far pieces - read from the disc when called)
	NM="${PG_NM:-sh-elf-nm}"; sy() { echo $((0x$("$NM" "$E" | grep " $1\$" | cut -d' ' -f1))); }
	S0=$(sy _pg_store); FAR=$(( $(sy _pg_far) - S0 ))
	python3 pgsum.py store.bin 0 $(( $(sy _pg_res) - S0 )) $(( $(sy _pg_res_end) - S0 )) $FAR $(( $(sy _pg_end) - S0 ))
	head -c $FAR store.bin > cd/COLD.BIN; tail -c +$(( FAR + 1 )) store.bin > cd/COLD2.BIN
	[ -s cd/COLD2.BIN ] || printf 'none' > cd/COLD2.BIN
	# (the cart's code must end below G.BIN, game.h GM_G_AT: the build stops here, not on the console's screen - docs/29)
	CS=$(stat -c %s cd/COLD.BIN); GA=$(sed -n 's/^#define GM_G_AT 0x\([0-9A-Fa-f]*\)u.*/\1/p' game.h)
	if [ "$CS" -gt $(( 0x$GA - 0x02400000 )) ]; then echo "conv.sh: error: COLD.BIN $CS bytes, past its room $(( 0x$GA - 0x02400000 ))" >&2; exit 1; fi
	python3 sums.py cd/PRG.BIN cd/COLD.BIN cd/G.BIN cd/SUMS.BIN   # (the loader's check of its memory: docs/31)
	exec "$REAL_CONV" -R .cold "$@";;
esac
exec "$REAL_CONV" "$@"
