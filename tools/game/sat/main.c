/* main.c - R-Type Leo Saturn, the game build (docs/18). The master SH-2 runs the translated V33 program (glue.c,
   shgen.py's code: hot functions in RAM-H, the rest in the cart), the slave SH-2 draws its picture: each frame the
   master hands over at the vblank (the ports of each raster part) is turned into VDP1 / VDP2 data by
   tools/pic/satconv.c, from the V33's own VRAM, palette and sprite RAM (docs/15-16).
   Jo Engine boots and reads the files (PRG.BIN, COLD.BIN, G.BIN: game data, the kit only - tools/game/pack_game.py);
   then the video chips and the interrupts are ours. */
#include <jo/jo.h>
#include "game.h"
#include "satconv.h"

#define VDP2_REG(o) (*(volatile uint16_t *)(0x25F80000 + (o)))
#define VDP2_VRAM ((volatile uint8_t *)0x25E00000)
#define VDP2_CRAM ((volatile uint16_t *)0x25F00000)
#define VDP1_REG(o) (*(volatile uint16_t *)(0x25D00000 + (o)))
#define VDP1_VRAM ((volatile uint8_t *)0x25C00000)
#define SCU_T0C (*(volatile uint32_t *)0x25FE0090)
#define SCU_T1MD (*(volatile uint32_t *)0x25FE0098)
#define NC(p) ((uint32_t)(p) | 0x20000000u)            /* (an address without the cache) */

/* VDP2 VRAM (docs/16): cells 0x00000-0x1FFFF (the resume hash 0x20000, G3.BIN 0x30000: docs/22, 25), the maps 0x40000-0x5FFFF (layer n's map m at index 16 + 2n + m), line
   scroll tables (NBG0 0x60000, NBG1 0x61000), the back colour 0x62000. VDP1 VRAM: commands at 0, sprite cells 0x20000 */
#define MAP_INDEX(n, m) (16 + 2 * (n) + (m))
#define LST0 0x60000
#define LST1 0x61000
#define BACKC 0x62000
#define LWT0 0x63000                              /* the line windows' tables (a layer's lines the M92 had off: docs/22) */
#define LWT1 0x64000
#define SCELL 0x20000
#define SPLIT_ADJ 1

volatile uint32_t gm_stat[16] __attribute__((used));
#ifdef SPRPROF
volatile uint32_t gm_sprprof[16] __attribute__((used));   /* (a test build: the sprites' parts, run totals in ticks - docs/26) */
#endif    /* (figures for Ymir's runner and the screen) */

/* ---- interrupts (the master's) */
#define SCU_IMS_RESTORE() (*(volatile uint32_t *)0x25FE00A0 = *(volatile uint32_t *)0x06000348)
static volatile uint16_t nbg2_x[2], nbg2_y[2], nbg2_mp[2]; static volatile int nbg2_split;
void __jo_smpc_vblank_in(void);
void jo_get_inputs_vblank(void);
void __jo_input_frame_start(void);
static void __attribute__((interrupt_handler)) vblank_out(void) { SCU_IMS_RESTORE(); }
static void report(int who);
static void __attribute__((interrupt_handler)) vblank_in(void)
{
	{ /* the slave stood 3 s (its pictures stand while the program's frames go on) or the master did: the report */
	  static uint32_t pic, pic_v, fr, fr_v, rep_v; uint32_t p = gm_stat[1], f = gm_frame_no, w = gm_where_m;
	  if (p != pic) { pic = p; pic_v = gm_vbl; }
	  if (f != fr) { fr = f; fr_v = gm_vbl; }
	  if (f > 600 && p && w != 7 && gm_vbl - rep_v > 60) {
	    if (gm_vbl - pic_v > 180 && gm_vbl - fr_v < 60) { rep_v = gm_vbl; report(1); }
	    else if (gm_vbl - fr_v > 180) { rep_v = gm_vbl; report(0); } } }
	gm_vblank();                              /* (glue.c: the M92's vblank, taken at the program's next interrupt point) */
	gm_stat[8] = gm_vbl; gm_stat[9] = gm_diag(0); gm_stat[10] = gm_fallbacks; gm_stat[11] = gm_diag(1); gm_stat[12] = gm_frame_no;
	VDP2_REG(0x090) = nbg2_x[0]; VDP2_REG(0x092) = nbg2_y[0]; VDP2_REG(0x048) = nbg2_mp[0]; VDP2_REG(0x04A) = nbg2_mp[0];
	if (nbg2_split) { SCU_T0C = (uint32_t)(nbg2_split + SPLIT_ADJ); SCU_T1MD = 1; }
	jo_get_inputs_vblank();
	__jo_smpc_vblank_in();
	SCU_IMS_RESTORE();
}
static void __attribute__((interrupt_handler)) timer0(void)
{
	VDP2_REG(0x090) = nbg2_x[1]; VDP2_REG(0x092) = nbg2_y[1]; VDP2_REG(0x048) = nbg2_mp[1]; VDP2_REG(0x04A) = nbg2_mp[1];
	SCU_IMS_RESTORE();
}
void __jo_core_set_interrupt_handler(const unsigned int vector, void (*handler)(void));
void __jo_core_enable_scu_interrupts(const unsigned int mask);

static void vdp_init(void)
{
	VDP2_REG(0x000) = 0x8010;                 /* TVMD: display on, 320 x 240 */
	VDP2_REG(0x00E) = 0x0300;                 /* RAMCTL: colour RAM mode 0, VRAM A and B in halves */
	static const uint16_t cyc[8] = { 0x4567, 0xEEEE, 0x4567, 0xEEEE, 0x0123, 0xEEEE, 0xEEEE, 0xEEEE };
	for (int i = 0; i < 8; i++) VDP2_REG(0x010 + 2 * i) = cyc[i];
	VDP2_REG(0x020) = 0x080F;                 /* BGON: NBG0-3, NBG3 colour 0 drawn */
	VDP2_REG(0x022) = 0; VDP2_REG(0x024) = 0; VDP2_REG(0x026) = 0x00F0;
	VDP2_REG(0x028) = 0; VDP2_REG(0x02A) = 0;
	for (int i = 0; i < 4; i++) VDP2_REG(0x030 + 2 * i) = 0;
	VDP2_REG(0x03A) = 0; VDP2_REG(0x03C) = 0;
	for (int n = 0; n < 2; n++) {
		VDP2_REG(0x040 + 4 * n) = (uint16_t)(MAP_INDEX(n, 0) | MAP_INDEX(n, 0) << 8);
		VDP2_REG(0x042 + 4 * n) = (uint16_t)(MAP_INDEX(n, 1) | MAP_INDEX(n, 1) << 8);
	}
	for (int o = 0x070; o <= 0x096; o += 2) VDP2_REG(o) = 0;
	VDP2_REG(0x078) = 1; VDP2_REG(0x07C) = 1; VDP2_REG(0x088) = 1; VDP2_REG(0x08C) = 1;
	VDP2_REG(0x098) = 0; VDP2_REG(0x09A) = 0x0606;
	VDP2_REG(0x0A0) = (uint16_t)(LST0 >> 17); VDP2_REG(0x0A2) = (uint16_t)((LST0 >> 1) & 0xFFFE);
	VDP2_REG(0x0A4) = (uint16_t)(LST1 >> 17); VDP2_REG(0x0A6) = (uint16_t)((LST1 >> 1) & 0xFFFE);
	VDP2_REG(0x0AC) = (uint16_t)(BACKC >> 17); VDP2_REG(0x0AE) = (uint16_t)((BACKC >> 1) & 0xFFFF);
	for (int o = 0x0C0; o <= 0x0DE; o += 2) VDP2_REG(o) = 0;
	/* the line windows (upload()): both over every line, their tables at LWT0 / LWT1 */
	VDP2_REG(0x0C0) = 0; VDP2_REG(0x0C2) = 0; VDP2_REG(0x0C4) = 0x27F; VDP2_REG(0x0C6) = 239;
	VDP2_REG(0x0C8) = 0; VDP2_REG(0x0CA) = 0; VDP2_REG(0x0CC) = 0x27F; VDP2_REG(0x0CE) = 239;
	VDP2_REG(0x0D8) = (uint16_t)(0x8000 | (LWT0 >> 17)); VDP2_REG(0x0DA) = (uint16_t)((LWT0 >> 1) & 0xFFFE);
	VDP2_REG(0x0DC) = (uint16_t)(0x8000 | (LWT1 >> 17)); VDP2_REG(0x0DE) = (uint16_t)((LWT1 >> 1) & 0xFFFE);
	VDP2_REG(0x0E0) = 0; VDP2_REG(0x0E2) = 0; VDP2_REG(0x0E4) = 0; VDP2_REG(0x0E6) = 0; VDP2_REG(0x0E8) = 0;
	VDP2_REG(0x0EA) = 0x0008; VDP2_REG(0x0EC) = 0; VDP2_REG(0x0EE) = 0;
	VDP2_REG(0x0F0) = 0x0502; VDP2_REG(0x0F2) = 0; VDP2_REG(0x0F4) = 0; VDP2_REG(0x0F6) = 0;
	VDP2_REG(0x0F8) = 0x0202; VDP2_REG(0x0FA) = 0x0204; VDP2_REG(0x0FC) = 0;
	for (int o = 0x100; o <= 0x11E; o += 2) VDP2_REG(o) = 0;
	VDP1_REG(0x00) = 0; VDP1_REG(0x02) = 0; VDP1_REG(0x04) = 2;
	VDP1_REG(0x06) = 0; VDP1_REG(0x08) = 0; VDP1_REG(0x0A) = (uint16_t)(40 << 9 | 240);
	volatile uint16_t *c = (volatile uint16_t *)VDP1_VRAM;
	for (int i = 0; i < 16 * 4; i++) c[i] = 0;
	c[0] = 0x0009; c[10] = 319; c[11] = 239;
	c[16] = 0x0008; c[16 + 6] = 0; c[16 + 7] = 0; c[16 + 10] = 319; c[16 + 11] = 239;
	c[32] = 0x000A; c[32 + 6] = 0; c[32 + 7] = 0;
	c[48] = 0x8000;
	for (int i = 0; i < 0x30000 / 4; i++) ((volatile uint32_t *)VDP2_VRAM)[i] = 0;   /* (cell 0 blank; not 0x30000-0x3FFFF: G3.BIN, read before - docs/25) */
	for (int i = 0x40000 / 4; i < 0x60000 / 4; i++) ((volatile uint32_t *)VDP2_VRAM)[i] = 0;
	__jo_core_set_interrupt_handler(0x40, vblank_in);
	__jo_core_set_interrupt_handler(0x41, vblank_out);
	__jo_core_set_interrupt_handler(0x43, timer0);
	__jo_core_enable_scu_interrupts((1 << 0) | (1 << 1) | (1 << 3) | (1 << 7));
}

/* ---- the picture (the slave) */
#define V33MEM ((const uint8_t *)NC(GM_V33))
#define V33MEMC ((const uint8_t *)GM_V33)
static struct sc_out SC;
static struct sc_in IN;
volatile int gm_vdp1_dirty = 1;               /* (menu.c: its own commands were drawn in the list) */
#ifdef SPRPROF
static uint16_t up_t[4];
#endif
#ifdef SPRPROF
extern volatile uint32_t gm_sprprof[16];
#endif
static uint16_t frt(void);
static void upload(void)
{
#ifdef SPRPROF
	up_t[0] = frt();
#endif
	struct sc_out *o = &SC;
	/* the colours as they are now, at the blank after the next frame: MAME shows a frame's pens with the palette after
	   the frame that follows (tools/pic/m92ref.cpp's rule - the intro's glow, written black and bright in turn each
	   frame, stays black; the title's colour cycle in step) */
	/* (not written since the last upload - the master's count of its palette writes, read first, past the cache: the
	   colours as they are, nothing to do; docs/28) */
	static uint32_t pg_last; static int pg_ok;
	extern volatile uint32_t gm_pgen;
	uint32_t pg = *(volatile uint32_t *)NC(&gm_pgen);
#ifdef GM_PGEN
	static uint8_t pg_n;                   /* (and every 32nd picture anyway: a writer the list lacks set right in ~0.5 s) */
#ifdef UPCHECK
	if (pg == pg_last && pg_ok) { const uint16_t *pal = (const uint16_t *)(V33MEMC + 0xf8800);
	  for (uint32_t a = (uint32_t)V33MEMC + 0xf8800; a < (uint32_t)V33MEMC + 0xf9000; a += 16) *(volatile uint32_t *)(0x40000000u | a) = 0;
	  for (int i = 0; i < 1024; i++) if (VDP2_CRAM[i] != (uint16_t)(pal[i] & 0x7fff)) { gm_sprprof[15] += 0x10000; break; } }
#endif
	if (pg != pg_last || !pg_ok || gm_vdp1_dirty || !(++pg_n & 31))
#endif
	{ /* (its 128 cache lines purged one by one - the associative purge area - then read through the cache: a read
	     without the cache costs ~60 cycles a word, 60 k a picture) */
	  pg_last = pg; pg_ok = 1;
	  for (uint32_t a = (uint32_t)V33MEMC + 0xf8800; a < (uint32_t)V33MEMC + 0xf9000; a += 16) *(volatile uint32_t *)(0x40000000u | a) = 0;
	  const uint16_t *pal = (const uint16_t *)(V33MEMC + 0xf8800);
	  for (int i = 0; i < 1024; i++) VDP2_CRAM[i] = (uint16_t)(pal[i] & 0x7fff);
	  *(volatile uint16_t *)(VDP2_VRAM + BACKC) = (uint16_t)(pal[0] & 0x7fff); }
#ifdef SPRPROF
	up_t[1] = frt();
#endif
	/* (a layer's lines as at the last picture - satconv's lchg, its raster parts the same: nothing below written; docs/28) */
	for (int n = 0; n < 2; n++) {
		volatile uint32_t *lt = (volatile uint32_t *)(VDP2_VRAM + (n ? LST1 : LST0));
		const struct sc_layer *ly = &o->nbg[n];
#ifdef UPCHECK                                  /* (a test: the skipped tables read back and compared - gm_sprprof[15]) */
		if (!ly->lchg) { for (int k = 0; k < SC_LINES; k++) if (lt[2 * k] != (uint32_t)(ly->line[k].x & 1023) << 16 || lt[2 * k + 1] != (uint32_t)((ly->line[k].y + 512 * ly->line[k].map) & 1023) << 16) gm_sprprof[15]++; continue; }
#else
		if (!ly->lchg) continue;
#endif
		for (int k = 0; k < SC_LINES; k++) { lt[2 * k] = (uint32_t)(ly->line[k].x & 1023) << 16; lt[2 * k + 1] = (uint32_t)((ly->line[k].y + 512 * ly->line[k].map) & 1023) << 16; }
	}
#ifdef SPRPROF
	up_t[2] = frt();
#endif
	{
#define MP4(i) ((uint16_t)((i) | (i) << 8))
		const struct sc_layer *ly = &o->nbg[2];
		if (ly->lchg) {
		int k0 = 0; while (k0 < SC_LINES - 1 && !ly->line[k0].on) k0++;
		uint16_t x0 = (uint16_t)(ly->line[k0].x & 511), y0 = (uint16_t)((ly->line[k0].y - k0) & 511), m0 = MP4(MAP_INDEX(2, ly->line[k0].map));
		int split = 0; uint16_t x1 = 0, y1 = 0, m1 = 0;
		for (int k = k0 + 1; k < SC_LINES; k++) {
			uint16_t x = (uint16_t)(ly->line[k].x & 511), y = (uint16_t)((ly->line[k].y - k) & 511), mp = MP4(MAP_INDEX(2, ly->line[k].map));
			if (x != x0 || y != y0 || mp != m0) { x1 = x; y1 = (uint16_t)(ly->line[k].y & 511); m1 = mp; split = k; break; }
		}
		*(volatile uint16_t *)NC(&nbg2_x[0]) = x0; *(volatile uint16_t *)NC(&nbg2_y[0]) = y0; *(volatile uint16_t *)NC(&nbg2_mp[0]) = m0;
		*(volatile uint16_t *)NC(&nbg2_x[1]) = x1; *(volatile uint16_t *)NC(&nbg2_y[1]) = y1; *(volatile uint16_t *)NC(&nbg2_mp[1]) = m1;
		*(volatile int *)NC(&nbg2_split) = split;
		}
		const struct sc_layer *l3 = &o->nbg[3];
		if (l3->lchg) {
		int k3 = 0; while (k3 < SC_LINES - 1 && !l3->line[k3].on) k3++;
		VDP2_REG(0x094) = (uint16_t)(l3->line[k3].x & 511); VDP2_REG(0x096) = (uint16_t)((l3->line[k3].y - k3) & 511);
		VDP2_REG(0x04C) = MP4(MAP_INDEX(3, l3->line[k3].map)); VDP2_REG(0x04E) = MP4(MAP_INDEX(3, l3->line[k3].map));
		}
	}
	/* the layers' lines the M92 had off (a playfield disabled for a raster part or a whole frame - the title's PF2):
	   a layer with none on is switched off (BGON); one with some off is hidden on those lines by a line window (two
	   windows: up to two such patterns a picture) */
	if (o->nbg[0].lchg || o->nbg[1].lchg || o->nbg[2].lchg || o->nbg[3].lchg) {
		static uint8_t wpat[2][SC_LINES], wvalid[2];
		uint16_t bgon = 0x0800, wctl[4] = { 0, 0, 0, 0 }; int used = 0, wl[2] = { -1, -1 };
		for (int n = 0; n < 4; n++) {
			const struct sc_layer *ly = &o->nbg[n];
			int non = ly->non;
			if (!non) continue;
			bgon |= (uint16_t)(1 << n);
			if (non == SC_LINES) continue;
			int w = -1;
			for (int j = 0; j < used; j++) { int s = 1; for (int k = 0; k < SC_LINES && s; k++) s = o->nbg[wl[j]].line[k].on == ly->line[k].on; if (s) w = j; }
			if (w < 0 && used < 2) { w = used; wl[used++] = n; }
			if (w < 0) continue;                       /* (a third pattern: shown on all lines) */
			wctl[n] = w ? 0x08 : 0x02;
			int same = wvalid[w]; for (int k = 0; k < SC_LINES && same; k++) same = wpat[w][k] == ly->line[k].on;
			if (!same) {
				volatile uint32_t *t = (volatile uint32_t *)(VDP2_VRAM + (w ? LWT1 : LWT0));
				for (int k = 0; k < 240; k++) t[k] = k < SC_LINES && !ly->line[k].on ? 0x0000027Fu : 0x0000FFFEu;   /* (start 0, end 639 / empty) */
				for (int k = 0; k < SC_LINES; k++) wpat[w][k] = ly->line[k].on;
				wvalid[w] = 1;
			}
		}
		VDP2_REG(0x020) = bgon; VDP2_REG(0x0D0) = (uint16_t)(wctl[0] | wctl[1] << 8); VDP2_REG(0x0D2) = (uint16_t)(wctl[2] | wctl[3] << 8);
	}
	/* (a slot that held a sprite command keeps its constant words - link, mode, size: not written again unless the menu
	   or the stop report drew over the list, gm_vdp1_dirty; docs/24) */
#ifdef SPRPROF
	up_t[3] = frt();
#endif
	static int cmax;
	if (gm_vdp1_dirty) { cmax = 0; gm_vdp1_dirty = 0; }
	volatile uint16_t *c = (volatile uint16_t *)VDP1_VRAM + 48;
	for (int i = 0; i < o->ncmd; i++, c += 16) {
		const struct sc_cmd *k = &o->cmds[i];
		c[0] = (uint16_t)((k->flip & 1 ? 0x10 : 0) | (k->flip & 2 ? 0x20 : 0));
		if (i >= cmax) { c[1] = 0; c[2] = 0x0080; c[5] = 0x0210; }
		c[3] = k->colr; c[4] = (uint16_t)((SCELL + k->cell * 128) >> 3);
		c[6] = (uint16_t)k->x; c[7] = (uint16_t)k->y;
	}
	if (o->ncmd > cmax) cmax = o->ncmd;
	c[0] = 0x8000;
}
/* (the slave's own free-running timer, the clock / 128) */
static uint16_t frt(void) { uint8_t h = *(volatile uint8_t *)0xfffffe12; return (uint16_t)(h << 8 | *(volatile uint8_t *)0xfffffe13); }
uint32_t sc_prof_clock(void) { return frt(); }
extern uint32_t sc_prof[8];
/* ---- the stop report (docs/22): the values of menu.c's gm_report */
volatile uint32_t gm_where_s;                 /* the slave: 1 waiting for a frame, 2 converting, 3 waiting for the blank, 4 the upload, 5 the sound */
void gm_report(int who, const uint32_t *v, int n);
static void report(int who)
{
	extern uint32_t gm_v33_psip(void), gm_v33_sp(void);
	uint32_t v[13] = { gm_v33_psip(), *(volatile uint32_t *)NC(&gm_where_m), *(volatile uint32_t *)NC(&gm_where_s),
	                   *(volatile uint32_t *)NC(&gm_frame_no), *(volatile uint32_t *)NC(&gm_stat[1]), *(volatile uint32_t *)NC(&gm_vbl),
	                   *(volatile uint32_t *)NC(&gm_fallbacks), *(volatile uint32_t *)NC(&gm_fb_from), gm_snd_stat[3],
	                   *(volatile uint32_t *)NC(&gm_save_stat), gm_v33_sp(), *(volatile uint32_t *)NC(&gm_fb_long),
	                   (uint32_t)SC.vbad << 16 | (uint32_t)SC.vbad_row };   /* (VRAM rows the write counts missed: docs/27) */
	gm_report(who, v, 13);
}
#define SWHERE(w) (*(volatile uint32_t *)NC(&gm_where_s) = (w))
static int gm_g3_len;
static uint16_t ht_cell_h[8192];                /* (satconv's hash table's cells - RAM-H: the cart had no room left, docs/22) */
static void slave_main(void)
{
	*(volatile uint8_t *)0xfffffe16 = (uint8_t)((*(volatile uint8_t *)0xfffffe16 & ~3) | 2);
	{ uint32_t sp; __asm__ volatile ("mov r15,%0" : "=r"(sp)); *(volatile uint32_t *)NC(&gm_stat[14]) = sp; }   /* (which CPU: its stack) */
	const uint8_t *g = (const uint8_t *)GM_G_AT;
	uint32_t nt = *(const uint32_t *)(g + 4), ns = *(const uint32_t *)(g + 8);
	/* RTG2 (pack_game.py, docs/22): the tile codes' bitmap and ranks, the tiles, the packed sprites in the cart; the
	   sprite codes' bitmap, ranks, map and offsets in VDP2 VRAM (G2.BIN) */
	(void)ns;
	IN.tbm = g + 16; IN.trk = g + 16 + 8192; IN.tiles = g + 16 + 8192 + 4096; IN.sprs = IN.tiles + nt * 32;
	{ const uint8_t *g2 = (const uint8_t *)GM_G2_VRAM; uint32_t nsc = 0;
	  for (int i = 0; i < 1024; i++) { uint32_t w = *(const volatile uint32_t *)(g2 + 4 * i); while (w) { w &= w - 1; nsc++; } }
	  IN.sbm = g2; IN.srk = g2 + 4096; IN.smap = g2 + 6144; IN.soff2 = g2 + ((6144 + 2 * nsc + 3) & ~3u); }
	if (gm_g3_len) { IN.sprs_over = (const uint8_t *)GM_G3_VRAM; IN.sprs_cut = (long)(GM_HT_KEY - GM_G_AT) - (long)(IN.sprs - g); }
#ifdef GM_VGEN
	{ extern volatile uint32_t gm_vgen[256], gm_vall; IN.vgen = (const volatile uint32_t *)NC(gm_vgen); IN.vall = (const volatile uint32_t *)NC(&gm_vall); }   /* (docs/27: read past the cache) */
#endif
	sc_tables((uint32_t *)GM_HT_KEY, ht_cell_h);   /* (the slave's alone: the keys through its cache, the cells in RAM-H) */
	SC.tcell = (uint8_t *)VDP2_VRAM; SC.scell = (uint8_t *)(VDP1_VRAM + SCELL);
	for (int n = 0; n < 4; n++) for (int m = 0; m < SC_MAPS; m++) SC.nbg[n].name[m] = (uint32_t *)(VDP2_VRAM + MAP_INDEX(n, m) * 0x4000);
	/* (what each name was made from - names made again only where the M92's map changed: the slave's alone, through
	   its cache; its purge each frame is for the V33's VRAM, these are written through) */
	for (int n = 0; n < 4; n++) for (int m = 0; m < SC_MAPS; m++) SC.nbg[n].src[m] = (uint32_t *)GM_SRC(n, m);
	sc_init(&SC);
	uint32_t done = 0, seen_f = 0, f_vbl = 0, last_v = 0, v_t = 0, rep_t = 0; uint16_t t_last = frt();
	for (;;) {
		SWHERE(5);
		gm_snd_service();                                     /* (the sound board's commands: snd.c) */
		SWHERE(1);
		uint32_t f = *(volatile uint32_t *)NC(&gm_frame_no);
		/* the master stood 3 s (no frame while the blanks go on, or no blank in 3 s of the slave's own clock): the report */
		{ uint16_t t = frt(); uint32_t vb = *(volatile uint32_t *)NC(&gm_vbl); v_t += (uint16_t)(t - t_last); t_last = t;
		  if (vb != last_v) { last_v = vb; v_t = 0; }
		  if (f != seen_f) { seen_f = f; f_vbl = vb; }
		  int menu = *(volatile uint32_t *)NC(&gm_where_m) == 7;
		  if (f > 600 && !menu && ((vb - f_vbl > 180) || v_t > 3u * 223000u) && (uint32_t)(vb - rep_t) > 60) { rep_t = vb; if (v_t > 3u * 223000u) v_t = 0; report(0); } }
		if (f == done) continue;
		done = f;
		const volatile struct gm_frame *fr = (const volatile struct gm_frame *)NC(&gm_frames[f & 1]);
		IN.nseg = fr->nseg > 8 ? 8 : fr->nseg;
		for (int i = 0; i < IN.nseg; i++) { IN.seg[i].y0 = fr->seg[i].y0; IN.seg[i].y1 = fr->seg[i].y1; for (int j = 0; j < 16; j++) IN.seg[i].ports[j] = fr->seg[i].ports[j]; }
		*(volatile uint8_t *)0xfffffe92 = (uint8_t)(*(volatile uint8_t *)0xfffffe92 | 0x10);   /* (the slave's cache purged: the V33's memory read through it, fresh) */
		IN.vram = (const uint16_t *)(V33MEMC + 0xd0000); IN.pal = (const uint16_t *)(V33MEMC + 0xf8800); IN.sbuf = (const uint16_t *)(V33MEMC + 0xf8000);
		const uint16_t *sctl = (const uint16_t *)(V33MEM + 0xf9000);
		IN.sprite_list = (sctl[2] & 0xff) == 8 ? ((0x100 - sctl[0]) & 0xff) * 4 : 0x400;
		uint16_t t0 = frt();
		SWHERE(2);
		sc_frame(&SC, &IN);
		uint16_t t1 = frt();
		SWHERE(3);
		uint32_t v = *(volatile uint32_t *)NC(&gm_vbl);
		{ uint32_t wt = 0; uint16_t tl = frt();                /* (the upload in the vblank; no blank in 3 s - the master's
		                                                          interrupts stand: the report from here, docs/27) */
		  while (*(volatile uint32_t *)NC(&gm_vbl) == v) {
			uint16_t t = frt(); wt += (uint16_t)(t - tl); tl = t;
			if (wt > 3u * 223000u && *(volatile uint32_t *)NC(&gm_frame_no) > 600) { wt = 0; report(0); } } }
		uint16_t t2 = frt();
		SWHERE(4);
		upload();
		uint16_t t3 = frt();
#ifdef SPRPROF
		gm_sprprof[11] += (uint16_t)(up_t[1] - up_t[0]); gm_sprprof[12] += (uint16_t)(up_t[2] - up_t[1]); gm_sprprof[13] += (uint16_t)(up_t[3] - up_t[2]); gm_sprprof[14] += (uint16_t)(t3 - up_t[3]);
#endif
		for (int i = 0; i < 4; i++) gm_stat[2 + (i < 3 ? i : 2)] = 0;
		gm_stat[2] = (uint32_t)(uint16_t)(sc_prof[1] - sc_prof[0]) * 128; gm_stat[3] = (uint32_t)(uint16_t)(sc_prof[2] - sc_prof[1]) * 128;
		gm_stat[4] = (uint32_t)(uint16_t)(sc_prof[3] - sc_prof[2]) * 128; gm_stat[7] = (uint32_t)(uint16_t)(sc_prof[4] - sc_prof[3]) * 128;
		gm_stat[14] = (uint32_t)(uint16_t)(t1 - sc_prof[4]) * 128;
		gm_stat[5] += (uint32_t)(uint16_t)(t1 - t0); gm_stat[15] += (uint32_t)(uint16_t)(t3 - t2);   /* (ticks of 128 cycles, run totals: convert, upload) */
		gm_stat[1]++; { extern volatile uint32_t gm_spare; gm_stat[6] = gm_spare; }   /* (the master's spare ticks: glue.c) */ gm_stat[13] = gm_save_stat;   /* (the save: save.c) */
#ifdef SPRPROF
		gm_sprprof[0] += (uint16_t)(sc_prof[5] - sc_prof[4]); gm_sprprof[1] += (uint16_t)(sc_prof[6] - sc_prof[5]); gm_sprprof[2] += (uint16_t)(t1 - sc_prof[6]); gm_sprprof[3]++; gm_sprprof[4] += (uint32_t)SC.ncmd; gm_sprprof[5] += (uint32_t)SC.snew; gm_sprprof[6] += (uint32_t)SC.tnew; gm_sprprof[7] += (uint16_t)(sc_prof[4] - sc_prof[0]); gm_sprprof[8] = (uint32_t)SC.vbad; if (SC.vbad && !gm_sprprof[9]) { gm_sprprof[9] = gm_sprprof[3]; gm_sprprof[10] = (uint32_t)SC.vbad_row; }
#endif
		*(volatile uint32_t *)NC(&gm_stat[0]) = f;
	}
}

static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
/* (the pad and the menu, the high scores: as each of the program's frames starts - glue.c; menu.c, save.c) */
void gm_frame_hook(void) { static uint32_t n;
#ifdef STALL_TEST                                 /* (a test of the stop report: the master stands at its frame 800) */
#if STALL_TEST == 2                               /* (STALL_TEST=2: with the interrupts as they are - the blanks stop too) */
	if (n == 800) for (;;) { }
#else
	if (n == 800) { __asm__ volatile("ldc %0,sr" : : "r"(0)); for (;;) { } }   /* (interrupts open: the blanks go on, as in a stall in the program) */
#endif
#endif
	gm_where_m = 5; gm_pad_frame(); gm_where_m = 6; gm_save_step(++n); gm_where_m = 4; }   /* (and the high scores' save: save.c) */

void jo_main(void)
{
	jo_core_init(JO_COLOR_Black);
	*(volatile uint16_t *)0x257efffe = 1;                     /* the 4 MB RAM cart */
	*(volatile uint32_t *)0x25fe00b0 = 0x23301ff0;
	*(volatile uint32_t *)0x25fe00b8 = 0x00000013;
	int len = 0;
	uint8_t *v = (uint8_t *)NC(GM_V33);
	/* the loading screen (docs/30): LOAD.BIN, 320 x 240 words of 15-bit colour (tools/game/pack_load.py), on Jo's NBG1
	   bitmap (VDP2 VRAM 0x00000-0x3FFFF) behind the text, which is where and how it was (the owner, 5 Dec). No file: black. */
	if (jo_fs_read_file_ptr("LOAD.BIN", v, &len) && len == 320 * 240 * 2) {
		jo_img img; img.width = 320; img.height = 240; img.data = (jo_color *)v;
		jo_vdp2_set_nbg1_image(&img, 0, 0);
	}
	jo_printf(2, 2, "RTYPE LEO SATURN GAME V12");
	len = 0;
	/* the effects first, through the V33's memory (before PRG.BIN): to the SCSP's RAM (snd.c) */
	jo_printf(2, 3, "READING SND.BIN ");
	if (!jo_fs_read_file_ptr("SND.BIN", v, &len)) len = 0;
	jo_printf(2, 4, "EFFECTS %d ", gm_snd_init(len ? v : 0, len));
	/* the sprites' index to VDP2 VRAM, through the V33's memory too (G2.BIN, pack_game.py) */
	jo_printf(2, 3, "READING PRG.BIN ");
	for (uint32_t i = 0; i < 0x100000; i += 4) *(uint32_t *)(v + i) = 0;
	if (!jo_fs_read_file_ptr("PRG.BIN", v, &len) || len != 0xc0010) { jo_printf(2, 4, "NO PRG.BIN"); jo_core_run(); return; }
	for (int i = 0; i < 16; i++) v[0xffff0 + i] = v[0xc0000 + i];   /* (the reset bytes after the ROM in the file) */
	for (int i = 0; i < 16; i++) v[0xc0000 + i] = 0;
	/* (the packed sprites past the cart's room: G3.BIN, for VDP2 VRAM 0x30000 - docs/25; none if the pack fits. Held in
	   the V33's page D until the loading picture, which lies there in VRAM, is done with: docs/30) */
	jo_printf(2, 3, "READING G3.BIN  ");
	if (!jo_fs_read_file_ptr("G3.BIN", v + 0xd0000, &len) || len > 0x10000) len = 0;
	gm_g3_len = len;
	/* (G2.BIN, for VDP2 VRAM 0x65000, held in the V33's pages E-F the same way: written at once it lay over the loading
	   text's screen - the characters all over the picture, docs/30) */
	jo_printf(2, 3, "READING G2.BIN  ");
	int g2_len = 0;
	if (!jo_fs_read_file_ptr("G2.BIN", v + 0xe0000, &g2_len) || g2_len > 0x80000 - 0x65000) { jo_printf(2, 4, "NO G2.BIN"); jo_core_run(); return; }
	jo_printf(2, 3, "READING COLD.BIN");
	if (!jo_fs_read_file_ptr("COLD.BIN", (void *)NC(0x02400000), &len) || (uint32_t)len > GM_G_AT - 0x02400000u) { jo_printf(2, 4, "NO COLD.BIN, OR TOO BIG"); jo_core_run(); return; }
	jo_printf(2, 3, "READING G.BIN   ");
	if (!jo_fs_read_file_ptr("G.BIN", (void *)NC(GM_G_AT), &len) || be32((const uint8_t *)NC(GM_G_AT)) != 0x52544732 || (uint32_t)len > GM_HT_KEY - GM_G_AT) { jo_printf(2, 4, "NO G.BIN"); jo_core_run(); return; }
	jo_printf(2, 4, "FILES READ");
	gm_save_init();                                           /* (the high scores saved before: save.c) */
	jo_core_tv_off();                                         /* (the loading picture's last lines are where G3.BIN goes) */
	for (int i = 0; i < gm_g3_len; i += 2) *(volatile uint16_t *)(GM_G3_VRAM + i) = (uint16_t)(v[0xd0000 + i] << 8 | v[0xd0001 + i]);
	for (int i = 0; i < g2_len; i += 2) *(volatile uint16_t *)(GM_G2_VRAM + i) = (uint16_t)(v[0xe0000 + i] << 8 | v[0xe0001 + i]);
	for (uint32_t i = 0xd0000; i < 0xfb000; i += 4) *(uint32_t *)(v + i) = 0;
	vdp_init();
	gm_menu_init();
	gm_stat[7] = 1;
	jo_core_exec_on_slave(slave_main);
	gm_stat[7] = 2;
	gm_run();
}
