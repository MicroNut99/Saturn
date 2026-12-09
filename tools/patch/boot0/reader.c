/* reader.c - docs/54: runs from the low work RAM (0x00280000). Reads MAIN.BIN (the game's program, as the first file
   was up to V35) from the CD into 0x06004000 by the CD block's commands, purges the cache and jumps to it. Its place
   and length on the disc are patched in by mk_boot0.py. */
typedef unsigned int u32; typedef unsigned short u16;
#define HIRQ (*(volatile u16 *)0x25890008)
#define CR1 (*(volatile u16 *)0x25890018)
#define CR2 (*(volatile u16 *)0x2589001C)
#define CR3 (*(volatile u16 *)0x25890020)
#define CR4 (*(volatile u16 *)0x25890024)
#define DTR (*(volatile u32 *)0x25818000)
#define CMOK 0x0001
#define DRDY 0x0002
#define ESEL 0x0040
#define EHST 0x0080
volatile u32 main_fad = 0xFADFAD01, main_size = 0x512E5120;   /* (patched) */
static u16 r[4];
static void cmd(u16 a, u16 b, u16 c, u16 d, u16 wait)
{
	while (!(HIRQ & CMOK)) { }
	HIRQ = (u16)~(CMOK | wait);
	CR1 = a; CR2 = b; CR3 = c; CR4 = d;
	while (!(HIRQ & CMOK)) { }
	r[0] = CR1; r[1] = CR2; r[2] = CR3; r[3] = CR4;
	if (wait) while ((HIRQ & wait) != wait) { }
}
#define VDP2R(o) (*(volatile u16 *)(0x25F80000 + (o)))
void reader(void)
{
	u32 fad = main_fad, n = (main_size + 2047) >> 11, got = 0;
	volatile u32 *dst = (volatile u32 *)0x26004000;             /* (cache-through) */
	/* the first sign that the game's code runs: the whole screen dark blue (VDP2's back screen, every layer and the
	   sprites off) - whatever the BIOS or a loader left on it. The game's own start sets VDP2 again. */
	*(volatile u16 *)(0x25E7FFFE) = 0xC000;                    /* (the colour, at the end of VRAM) */
	VDP2R(0x0AC) = 0x0003; VDP2R(0x0AE) = 0xFFFF;              /* BKTAU / BKTAL: one colour, VRAM 0x7FFFE */
	VDP2R(0x020) = 0;                                          /* BGON: no layer */
	VDP2R(0x0F0) = 0; VDP2R(0x0F2) = 0; VDP2R(0x0F4) = 0; VDP2R(0x0F6) = 0;   /* PRISA-D: no sprite */
	VDP2R(0x000) = 0x8000;                                     /* TVMD: display on, 320 x 224 */
	cmd(0x0600, 0, 0, 0, 0);                                   /* End Data Transfer */
	cmd(0x7500, 0, 0, 0, 0x0200);                              /* Abort File (EFLS) */
	cmd(0x4800 | 0xFC, 0, 0, 0, ESEL);                         /* Reset Selector: all */
	cmd(0x6000, 0, 0, 0, ESEL);                                /* Set Sector Length: 2048 */
	cmd(0x3000, 0, 0x0000, 0, ESEL);                           /* Set CD Device Connection: filter 0 */
	cmd(0x1080 | (u16)(fad >> 16), (u16)fad, 0x0080 | (u16)(n >> 16), (u16)n, 0);   /* Play Disc: FAD, n sectors */
	while (got < n) {
		u32 k;
		do { cmd(0x5100, 0, 0, 0, 0); k = r[3]; } while (!k);   /* Get Sector Number (partition 0) */
		if (k > n - got) k = n - got;
		cmd(0x6300, 0, 0, (u16)k, DRDY);                          /* Get Then Delete Sector Data */
		for (u32 i = 0; i < k * 512; i++) *dst++ = DTR;
		cmd(0x0600, 0, 0, 0, EHST);                               /* End Data Transfer */
		got += k;
	}
	*(volatile unsigned char *)0xFFFFFE92 = 0x10;            /* purge (the stub's code was at 0x06004000) */
	*(volatile unsigned char *)0xFFFFFE92 = 0x01;
	((void (*)(void))0x06004000)();
}
