/* snaphash.c - R-Type Leo Saturn (docs/17): the game state at each vblank interrupt, as a few checksums.
   stdin: records from gamelog.lua (or the PC host): "SNAP", n, frame (u32), the registers AW CW DW BW SP BP IX IY DS1
   PS SS DS0 and the IP returned to (u16), then page E (64 KB), VRAM (64 KB), page F8 (4 KB: sprites, palette).
   stdout: n, frame, the 13 registers, a CRC-32 per 4 KB (16 page E, 16 VRAM, 1 F8) - 4 + 4 + 26 + 132 bytes.
   The stack below SP is free space that the interrupts' timing fills differently: its 2 KB are zeroed first (SP is
   the value after the flags were pushed: the 2 KB below SP + 2). */
#include <stdio.h>
#include <stdint.h>
#include <string.h>

static uint32_t tab[256];
static uint32_t crc(const uint8_t *p, size_t n)
{
	uint32_t c = 0xffffffffu;
	while (n--) c = tab[(c ^ *p++) & 0xff] ^ (c >> 8);
	return ~c;
}
int main(void)
{
	for (uint32_t i = 0; i < 256; i++) { uint32_t c = i; for (int k = 0; k < 8; k++) c = (c >> 1) ^ (c & 1 ? 0xedb88320u : 0); tab[i] = c; }
	static uint8_t hdr[38], m[0x10000 + 0x10000 + 0x1000];
	while (fread(hdr, 1, sizeof hdr, stdin) == sizeof hdr) {
		if (memcmp(hdr, "SNAP", 4)) { fprintf(stderr, "snaphash: lost the record start\n"); return 1; }
		if (fread(m, 1, sizeof m, stdin) != sizeof m) break;
		uint16_t sp = (uint16_t)(hdr[12 + 8] | hdr[12 + 9] << 8);
		uint32_t top = (uint32_t)sp + 2, lo = top >= 0x800 ? top - 0x800 : 0;
		if (top > 0x10000) top = 0x10000;
		memset(m + lo, 0, top - lo);
		uint32_t out[33];
		for (int i = 0; i < 33; i++) out[i] = crc(m + 0x1000 * i, 0x1000);
		fwrite(hdr + 4, 1, 34, stdout);
		fwrite(out, 4, 33, stdout);
	}
	return 0;
}
