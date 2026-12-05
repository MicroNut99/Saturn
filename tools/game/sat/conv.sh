#!/bin/sh
# conv.sh - objcopy for Jo Engine's makefile (CONV=): the program file without the cart's section (.cold, linked at
# 0x02400000), which goes to cd/COLD.BIN instead. REAL_CONV: the real objcopy.
case "$*" in
*"-O binary"*.elf*) for a in "$@"; do case "$a" in *.elf) E=$a;; esac; done
	"$REAL_CONV" -O binary -j .cold "$E" cd/COLD.BIN
	# (the cart's code must end below G.BIN, game.h GM_G_AT: the build stops here, not on the console's screen - docs/29)
	CS=$(stat -c %s cd/COLD.BIN); GA=$(sed -n 's/^#define GM_G_AT 0x\([0-9A-Fa-f]*\)u.*/\1/p' game.h)
	if [ "$CS" -gt $(( 0x$GA - 0x02400000 )) ]; then echo "conv.sh: error: COLD.BIN $CS bytes, past its room $(( 0x$GA - 0x02400000 ))" >&2; exit 1; fi
	python3 sums.py cd/PRG.BIN cd/COLD.BIN cd/G.BIN cd/SUMS.BIN   # (the loader's check of its memory: docs/31)
	exec "$REAL_CONV" -R .cold "$@";;
esac
exec "$REAL_CONV" "$@"
