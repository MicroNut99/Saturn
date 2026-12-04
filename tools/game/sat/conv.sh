#!/bin/sh
# conv.sh - objcopy for Jo Engine's makefile (CONV=): the program file without the cart's section (.cold, linked at
# 0x02400000), which goes to cd/COLD.BIN instead. REAL_CONV: the real objcopy.
case "$*" in
*"-O binary"*.elf*) for a in "$@"; do case "$a" in *.elf) E=$a;; esac; done
	"$REAL_CONV" -O binary -j .cold "$E" cd/COLD.BIN
	exec "$REAL_CONV" -R .cold "$@";;
esac
exec "$REAL_CONV" "$@"
