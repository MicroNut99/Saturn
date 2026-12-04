/* main.c - R-Type Leo Saturn, the picture replay disc (docs/16): the captured windows' video state (W*.BIN, from
   tools/pic/capture.lua through pack.py) replayed frame by frame, each frame turned into VDP1 / VDP2 data by
   tools/pic/satconv.c and shown. No V33 code: this checks the picture's code on the Saturn's own video chips. Each frame
   is held, and the longword pic_snap says which one is on screen (Ymir's runner writes a picture each time it changes).
   Jo Engine for the boot and the CD; the video chips are then programmed here. The files are game data: kit only. */
#include <jo/jo.h>
#include "satconv.h"

#define VDP2_REG(o) (*(volatile uint16_t *)(0x25F80000 + (o)))
#define VDP2_VRAM ((volatile uint8_t *)0x25E00000)
#define VDP2_CRAM ((volatile uint16_t *)0x25F00000)
#define VDP1_REG(o) (*(volatile uint16_t *)(0x25D00000 + (o)))
#define VDP1_VRAM ((volatile uint8_t *)0x25C00000)
#define SCU_T0C (*(volatile uint32_t *)0x25FE0090)
#define SCU_T1MD (*(volatile uint32_t *)0x25FE0098)

/* VDP2 VRAM: cells 0x00000-0x3FFFF (bank A), the maps 0x40000-0x5FFFF (B0: layer n's map m at index 16 + 2n + m), line
   scroll tables (NBG0 0x60000, NBG1 0x61000), the back colour 0x62000. VDP1 VRAM: commands at 0, sprite cells 0x20000. */
#define MAP_INDEX(n, m) (16 + 2 * (n) + (m))
#define LST0 0x60000
#define LST1 0x61000
#define BACKC 0x62000
#define SCELL 0x20000
#ifndef SPLIT_ADJ
#define SPLIT_ADJ 1
#endif

volatile uint32_t pic_snap __attribute__((used));            /* (window index + 1) << 8 | frame: on screen now */
volatile uint32_t pic_stat[16] __attribute__((used));        /* figures for the runner */

static const char *const wins[] = { "W3704.BIN", "W6029.BIN", "W15957.BIN", "W16264.BIN", "W24315.BIN", "W29552.BIN",
	"W33362.BIN", "W37400.BIN", "W43135.BIN", "W49592.BIN", "W53648.BIN", "W61680.BIN" };
#define NWIN ((int)(sizeof wins / sizeof wins[0]))
#define NFRAME 6

/* ---- the M92's video state and its writes (tools/pic/m92state.h, in C) */
struct m92 { uint16_t vram[0x8000], spr[0x400], pal[0x400], sbuf[0x400], ports[16], sctl[8], vctl; int sprite_list; };
struct wr { int32_t beam; uint16_t kind; uint32_t a; uint16_t d, m; };
static void m92_list(struct m92 *s) { s->sprite_list = (s->sctl[2] & 0xff) == 8 ? ((0x100 - s->sctl[0]) & 0xff) * 4 : 0x400; }
static void m92_write(struct m92 *s, const struct wr *w)
{
	uint16_t d = w->d, m = w->m;
#define COMB(x) ((x) = (uint16_t)(((x) & ~m) | (d & m)))
	if (w->kind == 1) COMB(s->vram[((w->a - 0xd0000) >> 1) & 0x7fff]);
	else if (w->kind == 2) { uint32_t i = (w->a - 0xf8000) >> 1; if (i < 0x400) COMB(s->spr[i]); else COMB(s->pal[(i - 0x400) & 0x3ff]); }
	else if (w->kind == 3) COMB(s->ports[((w->a - 0x80) >> 1) & 15]);
	else if (w->kind == 4) {
		uint32_t i = ((w->a - 0xf9000) >> 1) & 7; COMB(s->sctl[i]);
		if (i == 2 && (m & 0xff)) m92_list(s);
		if (i == 4) for (int k = 0; k < 0x400; k++) s->sbuf[k] = s->spr[k];
	} else if (w->kind == 5) COMB(s->vctl);
#undef COMB
}

#define CART ((uint8_t *)0x02400000)                         /* (the 4 MB cart, cached) */
#define CART_NC ((uint8_t *)0x22400000)
static struct m92 *M;                                        /* (the low work RAM) */
static struct sc_out *SC;
static struct wr *W; static int nw, wpos, frame_first[NFRAME + 2];
static struct sc_in IN;
static uint8_t *gpack;

static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static uint16_t be16(const uint8_t *p) { return (uint16_t)(p[0] << 8 | p[1]); }

#define WSLOT(k) (0x100000 + (k) * 0x28000)                  /* (each window's file in the cart: 160 KB a slot) */
static int read_windows(void)
{
	int ok = 0, len = 0;
	for (int k = 0; k < NWIN; k++) if (jo_fs_read_file_ptr(wins[k], CART_NC + WSLOT(k), &len) && be32(CART_NC + WSLOT(k)) == 0x5254574e) ok++;
	return ok;
}
static int load_window(int k)
{
	uint8_t *buf = CART + WSLOT(k);
	if (be32(buf) != 0x5254574e) return 0;
	uint32_t nwords = be32(buf + 4), nrec = be32(buf + 8);
	const uint8_t *p = buf + 12;
	uint16_t *dst = M->vram;                                 /* (start.bin: VRAM, sprite RAM + palette, buffer, 32 ports, sprite control, video control) */
	for (uint32_t i = 0; i < 0x8000; i++) dst[i] = be16(p + 2 * i);
	for (uint32_t i = 0; i < 0x400; i++) M->spr[i] = be16(p + 2 * (0x8000 + i));
	for (uint32_t i = 0; i < 0x400; i++) M->pal[i] = be16(p + 2 * (0x8400 + i));
	for (uint32_t i = 0; i < 0x400; i++) M->sbuf[i] = be16(p + 2 * (0x8800 + i));
	for (uint32_t i = 0; i < 16; i++) M->ports[i] = be16(p + 2 * (0x8C00 + i));
	for (uint32_t i = 0; i < 8; i++) M->sctl[i] = be16(p + 2 * (0x8C20 + i));
	M->vctl = be16(p + 2 * 0x8C28);
	m92_list(M);
	p += 2 * nwords;
	/* the writes, frame by frame: a frame's writes start in the VBLANK after the last one's end (before its line 0) */
	W = (struct wr *)(CART + 0x300000); nw = 0;             /* (after the twelve slots: 0x100000 + 12 x 0x28000 = 0x2E0000) */
	int f = 0, low = 0; frame_first[0] = 0;
	for (uint32_t i = 0; i < nrec; i++, p += 14) {
		uint32_t beam = be32(p);
		if (beam == 0xffffffffu) { f++; if (f <= NFRAME) frame_first[f] = nw; low = 0; continue; }
		int32_t bm = (int32_t)beam;
		if (bm < 248 * 512) low = 1; else if (!low) bm -= 256 * 512;
		W[nw].beam = bm; W[nw].kind = be16(p + 4); W[nw].a = be32(p + 6); W[nw].d = be16(p + 10); W[nw].m = be16(p + 12); nw++;
	}
	frame_first[f + 1 <= NFRAME + 1 ? f + 1 : NFRAME + 1] = nw;
	return f;
}

/* one frame: the writes up to each raster part, MAME's way (m92ref's loop), then satconv */
static void build_frame(int n)
{
	int end = frame_first[n] < nw ? frame_first[n] : nw;   /* (the writes of frame n: from frame_first[n - 1] to frame_first[n]) */
	int last = 0;
	IN.nseg = 0;
	for (int line = 0; line <= 248; line++) {
		while (wpos < end && W[wpos].beam < line * 512) m92_write(M, &W[wpos++]);
		int y1 = line == 248 ? 247 : line;
		int raster = (int)M->ports[15] - 128;
		if (line == 248 || line == raster) {
			if (last <= y1 && IN.nseg < 8) { struct sc_seg *g = &IN.seg[IN.nseg++]; g->y0 = last; g->y1 = y1; for (int i = 0; i < 16; i++) g->ports[i] = M->ports[i]; }
			last = y1 + 1;
			if (line == 248) break;
		}
	}
	IN.vram = M->vram; IN.pal = M->pal; IN.sbuf = M->sbuf; IN.sprite_list = M->sprite_list;
	sc_frame(SC, &IN);
	while (wpos < end) m92_write(M, &W[wpos++]);
}

/* ---- the video chips */
/* (TVSTAT's VBLANK reads 1 while the display is off: frames are counted by the VBLANK-IN interrupt) */
static volatile uint32_t vbl_count;
static void wait_vblank_in(void) { uint32_t c = vbl_count; while (vbl_count == c) ; }
static volatile uint16_t nbg2_x[2], nbg2_y[2], nbg2_mp[2]; static volatile int nbg2_split;
#define MP4(i) ((uint16_t)((i) | (i) << 8))
/* (the SCU masks every interrupt when it gives one: each handler puts the mask back, the BIOS's copy at 0x06000348) */
#define SCU_IMS_RESTORE() (*(volatile uint32_t *)0x25FE00A0 = *(volatile uint32_t *)0x06000348)
static void __attribute__((interrupt_handler)) vblank_out(void) { SCU_IMS_RESTORE(); }
static void __attribute__((interrupt_handler)) vblank_in(void)
{
	vbl_count++;
	VDP2_REG(0x090) = nbg2_x[0]; VDP2_REG(0x092) = nbg2_y[0]; VDP2_REG(0x048) = nbg2_mp[0]; VDP2_REG(0x04A) = nbg2_mp[0];
	/* (timer 0 counts the HBLANK-INs from VBLANK-OUT; in Ymir the count reaches k at the end of line k - 1 only with
	   T0C = k + 1 - SPLIT_ADJ: measured against MAME's status bar, docs/16. The console decides.) */
	if (nbg2_split) { SCU_T0C = (uint32_t)(nbg2_split + SPLIT_ADJ); SCU_T1MD = 1; pic_stat[9] = (uint32_t)nbg2_split; }
	SCU_IMS_RESTORE();
}
static void __attribute__((interrupt_handler)) timer0(void)
{
	VDP2_REG(0x090) = nbg2_x[1]; VDP2_REG(0x092) = nbg2_y[1]; VDP2_REG(0x048) = nbg2_mp[1]; VDP2_REG(0x04A) = nbg2_mp[1];
	pic_stat[8]++;
	SCU_IMS_RESTORE();
}
void __jo_core_set_interrupt_handler(const unsigned int vector, void (*handler)(void));
void __jo_core_enable_scu_interrupts(const unsigned int mask);

static void vdp_init(void)
{
	VDP2_REG(0x000) = 0x8010;                 /* TVMD: display on, 320 x 240 */
	VDP2_REG(0x00E) = 0x0300;                 /* RAMCTL: colour RAM mode 0 (1,024 colours), VRAM A and B in halves */
	static const uint16_t cyc[8] = { 0x4567, 0xEEEE, 0x4567, 0xEEEE, 0x0123, 0xEEEE, 0xEEEE, 0xEEEE };
	for (int i = 0; i < 8; i++) VDP2_REG(0x010 + 2 * i) = cyc[i];   /* A0, A1: cells; B0: names; CPU in the rest */
#ifndef BGON
#define BGON 0x080F
#endif
	VDP2_REG(0x020) = BGON;                   /* BGON: NBG0-3, NBG3 colour 0 drawn */
	VDP2_REG(0x022) = 0;
	VDP2_REG(0x024) = 0x0000;                 /* SFSEL: code A */
	VDP2_REG(0x026) = 0x00F0;                 /* SFCODE A: colour codes 8-15 */
	VDP2_REG(0x028) = 0; VDP2_REG(0x02A) = 0; /* CHCTLA/B: 16 colours, 1 x 1 cells */
	for (int i = 0; i < 4; i++) VDP2_REG(0x030 + 2 * i) = 0;        /* PNCN: 2-word names */
	VDP2_REG(0x03A) = 0;                      /* PLSZ: 1 x 1 planes */
	VDP2_REG(0x03C) = 0;                      /* MPOFN */
	/* NBG0 / NBG1 (line tables, a line's Y explicit): planes A, B map 0, C, D map 1 (Y + 512). NBG2 / NBG3 (scroll
	   registers: a part's lines run on in Y, and wrap): all four planes the map of the part shown, switched at a split */
	for (int n = 0; n < 2; n++) {
		VDP2_REG(0x040 + 4 * n) = (uint16_t)(MAP_INDEX(n, 0) | MAP_INDEX(n, 0) << 8);
		VDP2_REG(0x042 + 4 * n) = (uint16_t)(MAP_INDEX(n, 1) | MAP_INDEX(n, 1) << 8);
	}
	for (int o = 0x070; o <= 0x096; o += 2) VDP2_REG(o) = 0;          /* scroll 0 */
	VDP2_REG(0x078) = 1; VDP2_REG(0x07C) = 1; VDP2_REG(0x088) = 1; VDP2_REG(0x08C) = 1;   /* NBG0 / NBG1 zoom 1.0 */
	VDP2_REG(0x098) = 0;                      /* ZMCTL */
	VDP2_REG(0x09A) = 0x0606;                 /* SCRCTL: NBG0 and NBG1 line scroll X and Y, each line */
	VDP2_REG(0x0A0) = (uint16_t)(LST0 >> 17); VDP2_REG(0x0A2) = (uint16_t)((LST0 >> 1) & 0xFFFE);
	VDP2_REG(0x0A4) = (uint16_t)(LST1 >> 17); VDP2_REG(0x0A6) = (uint16_t)((LST1 >> 1) & 0xFFFE);
	VDP2_REG(0x0AC) = (uint16_t)(BACKC >> 17); VDP2_REG(0x0AE) = (uint16_t)((BACKC >> 1) & 0xFFFF);
	for (int o = 0x0C0; o <= 0x0DE; o += 2) VDP2_REG(o) = 0;          /* no windows */
	VDP2_REG(0x0E0) = 0x0000;                 /* SPCTL: sprite type 0, palette data */
	VDP2_REG(0x0E2) = 0; VDP2_REG(0x0E4) = 0; VDP2_REG(0x0E6) = 0; VDP2_REG(0x0E8) = 0;
	VDP2_REG(0x0EA) = 0x0008;                 /* SFPRMD: NBG1 special priority per dot */
	VDP2_REG(0x0EC) = 0; VDP2_REG(0x0EE) = 0;
	VDP2_REG(0x0F0) = 0x0502;                 /* PRISA: sprite priority 0 -> 2, 1 -> 5 */
	VDP2_REG(0x0F2) = 0; VDP2_REG(0x0F4) = 0; VDP2_REG(0x0F6) = 0;
	VDP2_REG(0x0F8) = 0x0202;                 /* PRINA: NBG0 2, NBG1 2 */
	VDP2_REG(0x0FA) = 0x0204;                 /* PRINB: NBG2 4, NBG3 2 */
	VDP2_REG(0x0FC) = 0;
	for (int o = 0x100; o <= 0x11E; o += 2) VDP2_REG(o) = 0;          /* no colour calculation, no offsets */
	/* VDP1: 16-bit frame buffer, the buffer changed and erased each frame, drawing from the change */
	VDP1_REG(0x00) = 0; VDP1_REG(0x02) = 0; VDP1_REG(0x04) = 2;
	VDP1_REG(0x06) = 0; VDP1_REG(0x08) = 0; VDP1_REG(0x0A) = (uint16_t)(40 << 9 | 240);
	volatile uint16_t *c = (volatile uint16_t *)VDP1_VRAM;
	for (int i = 0; i < 16 * 4; i++) c[i] = 0;
	c[0] = 0x0009; c[10] = 319; c[11] = 239;                         /* system clipping */
	c[16] = 0x0008; c[16 + 6] = 0; c[16 + 7] = 0; c[16 + 10] = 319; c[16 + 11] = 239;   /* user clipping */
	c[32] = 0x000A; c[32 + 6] = 0; c[32 + 7] = 0;                    /* local coordinates */
	c[48] = 0x8000;                                                    /* end */
	/* the interrupts: VBLANK-IN and timer 0 (NBG2's raster split) here */
	__jo_core_set_interrupt_handler(0x40, vblank_in);
	__jo_core_set_interrupt_handler(0x41, vblank_out);
	__jo_core_set_interrupt_handler(0x43, timer0);
	__jo_core_enable_scu_interrupts((1 << 0) | (1 << 1) | (1 << 3));
}


static void upload(void)
{
	struct sc_out *o = SC;
	for (int i = 0; i < 1024; i++) VDP2_CRAM[i] = o->cram[i];
	*(volatile uint16_t *)(VDP2_VRAM + BACKC) = o->back;
	volatile uint32_t *v = (volatile uint32_t *)VDP2_VRAM;
	const uint32_t *t = (const uint32_t *)o->tcell;
	for (int i = 0; i < SC_TCELLS * 8; i++) v[i] = t[i];
	for (int n = 0; n < 4; n++)
		for (int m = 0; m < SC_MAPS; m++) {
			volatile uint32_t *d = (volatile uint32_t *)(VDP2_VRAM + MAP_INDEX(n, m) * 0x4000);
			for (int i = 0; i < 64 * 64; i++) d[i] = o->nbg[n].name[m][i];
		}
	/* NBG0 / NBG1: a line table each (X, Y + 512 for the second map); NBG2 / NBG3: scroll registers */
	for (int n = 0; n < 2; n++) {
		volatile uint32_t *lt = (volatile uint32_t *)(VDP2_VRAM + (n ? LST1 : LST0));
		const struct sc_layer *ly = &o->nbg[n];
		for (int k = 0; k < SC_LINES; k++) { lt[2 * k] = (uint32_t)(ly->line[k].x & 1023) << 16; lt[2 * k + 1] = (uint32_t)((ly->line[k].y + 512 * ly->line[k].map) & 1023) << 16; }
	}
	{   /* NBG2: its first line's scroll, and where it changes (one split at most here) */
		const struct sc_layer *ly = &o->nbg[2];
		int k0 = 0; while (k0 < SC_LINES - 1 && !ly->line[k0].on) k0++;
		/* (a part's Y: its first line's map row less the line, in the map's 512 - the planes all show that map) */
		nbg2_x[0] = (uint16_t)(ly->line[k0].x & 511); nbg2_y[0] = (uint16_t)((ly->line[k0].y - k0) & 511); nbg2_mp[0] = MP4(MAP_INDEX(2, ly->line[k0].map));
		nbg2_split = 0;
		for (int k = k0 + 1; k < SC_LINES; k++) {
			uint16_t x = (uint16_t)(ly->line[k].x & 511), y = (uint16_t)((ly->line[k].y - k) & 511), mp = MP4(MAP_INDEX(2, ly->line[k].map));
			/* (a write of SCYN2 restarts NBG2's line count: from the split on, its Y is the map row of that line) */
			if (x != nbg2_x[0] || y != nbg2_y[0] || mp != nbg2_mp[0]) { nbg2_x[1] = x; nbg2_y[1] = (uint16_t)(ly->line[k].y & 511); nbg2_mp[1] = mp; nbg2_split = k; break; }
		}
		const struct sc_layer *l3 = &o->nbg[3];
		VDP2_REG(0x094) = (uint16_t)(l3->line[0].x & 511); VDP2_REG(0x096) = (uint16_t)((l3->line[0].y) & 511);
		VDP2_REG(0x04C) = MP4(MAP_INDEX(3, l3->line[0].map)); VDP2_REG(0x04E) = MP4(MAP_INDEX(3, l3->line[0].map));
	}
	/* VDP1: the sprite cells, then the commands after the three set-up ones */
	volatile uint32_t *sv = (volatile uint32_t *)(VDP1_VRAM + SCELL);
	const uint32_t *s = (const uint32_t *)o->scell;
	for (int i = 0; i < SC_SCELLS * 32; i++) sv[i] = s[i];
	volatile uint16_t *c = (volatile uint16_t *)VDP1_VRAM + 48;
	for (int i = 0; i < o->ncmd; i++, c += 16) {
		const struct sc_cmd *k = &o->cmd[i];
		c[0] = (uint16_t)((k->flip & 1 ? 0x10 : 0) | (k->flip & 2 ? 0x20 : 0)); c[1] = 0;
		c[2] = 0x0080;                                      /* PMOD: 16-colour bank, end codes off, pen 0 transparent */
		c[3] = k->colr; c[4] = (uint16_t)((SCELL + k->cell * 128) >> 3); c[5] = 0x0210;
		c[6] = (uint16_t)k->x; c[7] = (uint16_t)k->y;
	}
	c[0] = 0x8000;
	{ uint32_t bad = 0, first = 0xffffffffu; for (int i = 0; i < SC_TCELLS * 8; i++) if (v[i] != t[i]) { if (!bad) first = (uint32_t)i; bad++; }
	  pic_stat[4] = bad; pic_stat[5] = first; pic_stat[6] = v[0]; pic_stat[7] = t[0]; }
	pic_stat[0] = (uint32_t)o->ncmd; pic_stat[1] = (uint32_t)o->tnew; pic_stat[2] = (uint32_t)o->snew; pic_stat[3] = (uint32_t)o->warn;
}

void jo_main(void)
{
	jo_core_init(JO_COLOR_Black);
	/* the 4 MB RAM cart (as the timing disc) */
	*(volatile uint16_t *)0x257efffe = 1;
	*(volatile uint32_t *)0x25fe00b0 = 0x23301ff0;
	*(volatile uint32_t *)0x25fe00b8 = 0x00000013;
	int len = 0;
	jo_printf(2, 2, "RTYPE LEO SATURN PICTURE REPLAY");
	if (!jo_fs_read_file_ptr("G.BIN", CART_NC, &len) || be32(CART_NC) != 0x52544750) { jo_printf(2, 4, "NO G.BIN"); jo_core_run(); return; }
	gpack = CART;
	uint32_t nt = be32(gpack + 4), ns = be32(gpack + 8);
	IN.tidx = (const uint16_t *)(gpack + 12); IN.sidx = IN.tidx + 65536;
	IN.tiles = gpack + 12 + 2 * (65536 + 32768); IN.sprs = IN.tiles + nt * 32; (void)ns;
	M = (struct m92 *)0x00200000;
	SC = (struct sc_out *)(0x00200000 + ((sizeof(struct m92) + 15) & ~15u));
	/* (all the windows read first: the CD is not used once the video chips are taken over) */
	pic_stat[15] = 1;
	int nok = read_windows();
	pic_stat[15] = 2; pic_stat[14] = (uint32_t)nok;
	jo_printf(2, 4, "%d WINDOWS READ", nok);
	vdp_init();
	pic_stat[15] = 3;
	for (int k = 0; k < NWIN; k++) {
		pic_stat[13] = (uint32_t)k;
		int nf = load_window(k);
		pic_stat[15] = 4; pic_stat[12] = (uint32_t)nf;
		sc_init(SC);
		pic_stat[15] = 5;
		wpos = 0;
		for (int n = 1; n <= nf && n <= NFRAME; n++) {
			build_frame(n);
			pic_stat[15] = 6;
			wait_vblank_in();
			upload();
			for (int i = 0; i < 4; i++) wait_vblank_in();     /* (VDP1 draws at the next change, shown at the one after) */
			pic_snap = (uint32_t)((k + 1) << 8 | n);
			for (int i = 0; i < 2; i++) wait_vblank_in();
		}
	}
	pic_snap = 0xffff;
	for (;;) wait_vblank_in();
}
