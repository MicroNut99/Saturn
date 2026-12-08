/* glue.c - R-Type Leo Saturn, the game build (docs/18): the translated V33 program's surroundings on the master SH-2 -
   the state, the board (m92m.c), the pads, the real time (the Saturn's VBLANK gives the M92's), MAME's core in C for
   code the translation lacks (v33c.c, nec_c.py), and the frame handed to the slave for the picture. */
#include "rt.h"
#include "m92m.h"
#include "game.h"

struct v33_state v33;
uint8_t v33_e[V33_HWSIZE] __attribute__((aligned(16)));      /* (page E: the stack and the work RAM, in RAM-H) */
const uint8_t v33_parity[256] = {
#define P2(n) n, n ^ 1, n ^ 1, n
#define P4(n) P2(n), P2(n ^ 1), P2(n ^ 1), P2(n)
#define P6(n) P4(n), P4(n ^ 1), P4(n ^ 1), P4(n)
	P6(1), P6(0), P6(0), P6(1)
};
struct m92m board;
extern uint16_t v33_idle_ps, v33_idle_ip, v33_idle_ip2;
void v33_tables(void);
#include "pg.h"
void v33_run(int (*stop)(void));

/* ---- the V33's bus for MAME's core (rt.h's layout: the byte at a is at a ^ 1; page E in v33_e) */
static uint8_t *mb(uint32_t a) { a &= 0xfffff; return V33_INE(a) ? &v33_e[(a - V33_HWLO) ^ 1] : &v33_mem[a ^ 1]; }
uint8_t v33c_rb(uint32_t a) { return *mb(a); }
uint16_t v33c_rw(uint32_t a) { return (uint16_t)(*mb(a) | *mb(a + 1) << 8); }
/* the M92's VRAM written: a count for each 256 bytes, raised after the write, read by the slave before it reads the row
   (satconv in->vgen, docs/27); gm_vall for a write that cannot be placed */
volatile uint32_t gm_vgen[256], gm_vall;
volatile uint8_t gm_vblk[2048] __attribute__((aligned(4)));                 /* (docs/42: a count for each 8 entries of a row, raised before the row's) */
volatile uint32_t gm_pgen;                    /* (the palette written: docs/28) */
void v33c_wb(uint32_t a, uint8_t d) { a &= 0xfffff; if (a < 0xc0000 || a >= 0xffff0) return; *mb(a) = d; if (a - 0xd0000 < 0x10000) { gm_vblk[(a - 0xd0000) >> 5]++; gm_vgen[(a - 0xd0000) >> 8]++; } else if (a - 0xf8800 < 0x800) gm_pgen++; }
void v33c_ww(uint32_t a, uint16_t d) { v33c_wb(a, (uint8_t)d); v33c_wb(a + 1, (uint8_t)(d >> 8)); }
void v33_wb_slow(uint32_t a, uint8_t d) { v33c_wb(a, d); }

/* ---- the ports: the board's, the pads and switches (MAME's rtypeleo: P1 right 01, left 02, down 04, up 08, button 2
   40h, button 1 80h, active low; COINS_DSW3: start 1 01, start 2 02, coin 1 04, bit 7 the sprite DMA done; DSW as
   MAME's default, FFBFh) */
volatile uint16_t gm_pad1 = 0xffff, gm_coins = 0xffff;       /* (main.c: from the Saturn's pad each frame) */
static uint16_t in_port(uint32_t p)
{
	uint16_t d;
	if (m92m_in(&board, p, &d)) return d;
	switch (p & 0xfe) {
	case 0x00: return gm_pad1;
	case 0x02: return gm_coins | 0x0080;
	case 0x04: return gm_dsw();                          /* (the menu's DIP switches: menu.c) */
	default: return 0xffff;
	}
}
uint16_t io_rw(uint32_t p) { return in_port(p); }
uint8_t io_rb(uint32_t p) { uint16_t d = in_port(p); return (uint8_t)((p & 1) ? d >> 8 : d); }
/* (port 00h's low byte: a command to the sound board - snd.c, docs/20) */
void io_ww(uint32_t p, uint16_t d) { if ((p & 0xff) == 0) gm_snd_push((uint8_t)d); m92m_out(&board, p, d, 0xffff); }
void io_wb(uint32_t p, uint8_t d) { if (p & 1) m92m_out(&board, p, (uint16_t)(d << 8), 0xff00); else { if ((p & 0xff) == 0) gm_snd_push(d); m92m_out(&board, p, d, 0x00ff); } }
uint8_t v33c_io_rb(uint32_t p) { return io_rb(p); }
uint16_t v33c_io_rw(uint32_t p) { return io_rw(p); }
void v33c_io_wb(uint32_t p, uint8_t d) { io_wb(p, d); }
void v33c_io_ww(uint32_t p, uint16_t d) { io_ww(p, d); }

/* ---- code the translation lacks: MAME's core; a call it makes runs to its return there (the callee's translation
   stores at its return only the flags its known callers read - docs/17) */
void v33c_step(struct v33_state *st);
volatile uint32_t gm_fallbacks;
/* where each CPU is (the stop report, docs/22): the master 1 the program, 2 the fallback, 3 a wait loop, 4 an interrupt's
   vector, 5 the frame hook, 6 the save, 7 the menu; the last fallback's entry and its longest run */
volatile uint32_t gm_where_m, gm_fb_from, gm_fb_long;
/* (docs/33: written through the cache - a write always goes on to the memory too, SH7604 manual 8.4.2 - so the master's
   own reads of it, through the cache, are right as well. Written past the cache it left the cache's copy as it was,
   8.4.3: the blank's handler could read an old value. The slave reads it past its cache.) */
#define WHERE(w) (gm_where_m = (w))
static int is_call(void)
{
	uint32_t a = ((uint32_t)v33.s[PS] << 4) + v33.ip;
	for (int k = 0; k < 4; k++) {
		uint8_t op = v33c_rb(a + k);
		if (op == 0x26 || op == 0x2e || op == 0x36 || op == 0x3e) continue;
		if (op == 0xe8 || op == 0x9a) return 1;
		if (op == 0xff) { uint8_t m = v33c_rb(a + k + 1); return ((m >> 3) & 7) == 2 || ((m >> 3) & 7) == 3; }
		return 0;
	}
	return 0;
}
#ifdef GM_FBLOG                               /* (a test: where the fallback is entered, how often and how long - docs/22) */
struct fbl { uint32_t a, n, ins; } gm_fbl[256];
#endif
int v33_is_open(uint16_t ps, uint16_t ip);
int v33_has_fn(uint16_t ps, uint16_t ip);
void v33_fallback(uint32_t linear)
{
	(void)linear;
#ifdef GM_FBLOG
	uint32_t fa = (uint32_t)v33.s[PS] << 16 | v33.ip, f0 = gm_fallbacks; int fi = (int)((fa * 2654435761u) >> 24), fk = 0;
	while (gm_fbl[fi].n && gm_fbl[fi].a != fa && ++fk < 256) fi = (fi + 1) & 255;
#endif
	WHERE(2); gm_fb_from = (uint32_t)v33.s[PS] << 16 | v33.ip;
	int call = is_call();
	uint16_t sp0 = (uint16_t)v33.w[SP];
	uint32_t n = 0; int whole = 0;
	do {
		/* (on the core every instruction is an interrupt point, as on the V33: the wait loops and the interrupts here too) */
		if (v33.s[PS] == 0x3000 && (v33.ip == 0x078c || v33.ip == 0x070c)) v33_idle();
		if (v33.no_int) v33.no_int = 0;
		else if (v33.irq_pend && v33.IF) { v33_irq(); if (v33_unwind) { v33_unwind = 0; } }
		v33c_step(&v33); n++;
		/* (docs/29) a call: into a subroutine whose translation keeps every flag at its returns (xlat --open), or into
		   code the translation lacks - back to the dispatcher; into any other subroutine of the translation - on the
		   core to its return, as before (its returns keep only the flags its known callers read) */
		if (call && n == 1) whole = v33_has_fn((uint16_t)v33.s[PS], v33.ip) && !v33_is_open((uint16_t)v33.s[PS], v33.ip);
	} while (whole && (int16_t)((uint16_t)v33.w[SP] - sp0) < 0 && n < 2000000);
	gm_fallbacks += n; if (n > gm_fb_long) gm_fb_long = n;
	WHERE(1);
#ifdef GM_FBLOG
	gm_fbl[fi].a = fa; gm_fbl[fi].n++; gm_fbl[fi].ins += gm_fallbacks - f0;
#endif
	/* (the segment bases the generated code keeps beside the registers, v33state.h's sb[]: MAME's core does not keep
	   them; v33_run's dispatcher sets them again when it enters generated code - gen_enter, gen_bases) */
}

/* ---- the interrupts in real time: the Saturn's VBLANK-IN (main.c) counts frames and asks for one; the program takes
   it at its next interrupt point or at its wait loop. There the board gives the raster and sound interrupts first
   (m92m_wait), and the vblank one when a Saturn frame has passed */
volatile uint32_t gm_vbl;                                    /* (main.c's VBLANK-IN) */
static uint32_t vbl_taken;
volatile struct gm_frame gm_frames[2]; volatile uint32_t gm_frame_no;   /* (the picture's frames, to the slave) */
static int vbl_due(void) { return gm_vbl != vbl_taken; }
void gm_vblank(void)
{
	gm_vbl++;
	if (board.pic_base && !(board.pic_mask & 1)) v33.irq_pend = 1;   /* (not before the program has set up its controller) */
}
/* (the master's spare time: the clock ticks spent in the wait loops - its FRT at clock / 128, gm_run) */
#ifndef GM_SPARE_FROM
#define GM_SPARE_FROM 1300                         /* (counted from this vblank: in the Ymir play test, play) */
#endif
volatile uint32_t gm_spare; static uint16_t sp_last; static int sp_in;
static uint16_t mfrt(void) { uint8_t h = *(volatile uint8_t *)0xfffffe12; return (uint16_t)(h << 8 | *(volatile uint8_t *)0xfffffe13); }
#ifdef GATE_DEBUG                             /* (a test: 0 held in a handler, 1 no blank, 2 the stack rule's end, 3 gm_irq_done's, 4 the wait loop's; where held) */
volatile uint32_t gm_gate[8];
#define GATE_N(k) (gm_gate[k]++)
#define GATE_AT() (gm_gate[6] = (uint32_t)v33.s[PS] << 16 | v33.ip, gm_gate[7] = (uint32_t)vbl_sp << 16 | (uint16_t)v33.w[SP])
#else
#define GATE_N(k) ((void)0)
#define GATE_AT() ((void)0)
#endif
void gm_commit(void);
static uint8_t pub_pend, pub_rows;        /* (a frame's parts are in, its number not yet given: publish, commit) */
static uint8_t in_vbl; static uint16_t vbl_sp;   /* (a vblank's handler is running: v33_irq_vector, docs/32) */
void v33_idle(void)
{
	if (in_vbl) { in_vbl = 0; GATE_N(4); }       /* (the wait loops are the main program's: no handler runs) */
	if (pub_pend) gm_commit();
	{ uint16_t t = mfrt(); if (sp_in && gm_vbl >= GM_SPARE_FROM) gm_spare += (uint16_t)(t - sp_last); sp_last = t; sp_in = 1; }
	{ extern int gm_spr_master(void); if (gm_spr_master()) sp_last = mfrt(); }   /* (docs/49: the sprites' list, in the time left - not counted as spare) */
	WHERE(3);
	if (v33.irq_pend) return;
	uint16_t w32 = *(const uint16_t *)(v33_e + 0x32);           /* (the word at E0032: an even word is one load) */
	if (v33.ip == 0x078c ? w32 < 2 : v33.ip == 0x070c ? w32 == 0 : 1) return;
	if (m92m_wait(&board) && board.pending != 0) { v33.irq_pend = 1; return; }   /* (a raster line ahead, a sound answer) */
	board.pending = -1;
	if (vbl_due()) { board.pending = 0; v33.irq_pend = 1; }
}
/* the frame just ended goes to the slave: its video ports as each raster interrupt left them (m92m's parts) */
/* (docs/33) A frame goes to the slave in two steps: its raster parts and ports as the frame that ended had them
   (publish), then its number, with the copies of the palette, a rowscroll table and - the slave busy - the sprite RAM
   (commit). Both at the vblank, before the game's handler runs. With GM_COMMIT_LATE the number is given when the
   handler has ended - the handler writes the next picture's tiles, rowscroll table and palette and starts the sprite
   DMA, and the slave reads the V33's memory while it does: tried, and in the console model 32 of 51 pictures of demo 1
   were not MAME's, against 24 so. Neither is right: what MAME draws at a vblank is that frame's ports with the tiles
   and the sprite buffer as the handler before left them - the slave would have to read them before the vblank. Open. */
static void publish(void)
{
	uint32_t k = (gm_frame_no + 1) & 1;
	volatile struct gm_frame *f = (volatile struct gm_frame *)((uint32_t)&gm_frames[k] | 0x20000000);   /* (cache-through) */
	int n = board.nseg;
	for (int i = 0; i < n; i++) {
		f->seg[i].y0 = (int16_t)(i ? board.seg[i].y0 + 1 : 0);      /* (MAME: a raster line's own picture is the old part's) */
		f->seg[i].y1 = (int16_t)(i + 1 < n ? board.seg[i + 1].y0 : 247);
		for (int j = 0; j < 16; j++) f->seg[i].ports[j] = board.seg[i].ports[j];
	}
	f->nseg = n;
	pub_rows = 0;
	for (int L = 0; L < 2; L++) for (int i = 0; i < n; i++) if (board.seg[i].ports[12 + L] & 0x40) pub_rows |= (uint8_t)(1 << L);
	pub_pend = 1;                               /* (the frame goes to the slave when the vblank's handler has ended: commit) */
}
static void commit(void)
{
	uint32_t k = (gm_frame_no + 1) & 1;
	volatile struct gm_frame *f = (volatile struct gm_frame *)((uint32_t)&gm_frames[k] | 0x20000000);
	pub_pend = 0;
	/* (docs/33: the palette as this frame ends - a copy when a colour was written, and each 32nd frame for a writer the
	   list of them lacks; two places in turn, the place's number 0 while it is written) */
	{ static uint32_t ps_gen = 0xffffffffu, ps_seq, ps_prev = 0xffffffffu; static uint8_t ps_idx, ps_n;
#ifdef GM_PGEN
	  if (gm_pgen != ps_gen || !(++ps_n & 31))
#else
	  (void)ps_n;                              /* (no list of the palette's writers in this build: every frame) */
#endif
	  {
	    ps_gen = gm_pgen; ps_idx ^= 1; ps_seq++;
	    volatile uint32_t *mark = (volatile uint32_t *)((GM_PSNAP + 0x1000u + 4u * ps_idx) | 0x20000000u);
	    volatile uint32_t *d = (volatile uint32_t *)((GM_PSNAP + 0x800u * ps_idx) | 0x20000000u);
	    const uint32_t *sp = (const uint32_t *)(v33_mem + 0xf8800);
	    /* (docs/46: by 64-byte pieces against the master's own copy - only the pieces that differ are written, those of
	       this copy and of the one before (the place holds the copy two before); the slave reads only this copy's, when
	       it took the one before. Up to V26 all 2 KB each time, and the slave read all 2 KB back: 16 k cycles a frame in
	       the model in Area 5, where a few colours turn every frame) */
	    static uint32_t ps_sh[512]; static uint8_t ps_full = 2;
	    uint32_t now = 0, bit = 1;
	    *mark = 0;
	    for (int ch = 0; ch < 32; ch++, bit <<= 1) {
	      const uint32_t *s = sp + 16 * ch; uint32_t *h = ps_sh + 16 * ch; uint32_t x = 0;
	      for (int j = 0; j < 16; j++) x |= s[j] ^ h[j];
	      if (x) { now |= bit; for (int j = 0; j < 16; j++) h[j] = s[j]; }
	      if (ps_full || ((now | ps_prev) & bit)) { volatile uint32_t *q = d + 16 * ch; for (int j = 0; j < 16; j++) q[j] = s[j]; }
	    }
	    if (ps_full) { ps_full--; now = 0xffffffffu; }
	    ps_prev = now;
	    *mark = ps_seq;
	  }
	  f->pal_mask = ps_prev; f->pal_seq = ps_seq; f->pal_idx = ps_idx; f->no = gm_frame_no + 1; }   /* (the mask of the copy pal_seq names) */
	/* (docs/33: a playfield with rowscroll - its control's bit 6, the title's logo - has its table copied too, 512 words,
	   two places in turn: the slave read it as the master wrote the next frame's, the picture's lower lines a frame old.
	   f->rs: bit L the table is there, bit 4 + L which of the two) */
	{ static uint8_t rs_idx[2]; uint32_t rs = 0;
	  for (int L = 0; L < 2; L++) {
	    if (!(pub_rows >> L & 1)) continue;
	    rs_idx[L] ^= 1; rs |= 1u << L | (uint32_t)rs_idx[L] << (4 + L);
	    volatile uint32_t *d = (volatile uint32_t *)((GM_RSNAP + 0x400u * (2 * L + rs_idx[L])) | 0x20000000u);
	    const uint32_t *sp = (const uint32_t *)(v33_mem + 0xdf400 + 0x400 * L);
	    for (int i = 0; i < 256; i += 4) { d[i] = sp[i]; d[i + 1] = sp[i + 1]; d[i + 2] = sp[i + 2]; d[i + 3] = sp[i + 3]; }
	  }
	  f->rs = rs; }
	/* (docs/33: the sprite RAM. The slave copies it as it takes a frame - right when it does so at once: the vblank's
	   handler runs now, the main loop builds the next list after it. A slave still at the picture before takes this
	   frame later, the builder at work: it kept its last copy, a frame old - the title's logo, a mask of sprites over
	   PF2, a line apart from it while it moves. So when the slave is not waiting (its word: 1 or 5), the copy is made
	   here, 2 KB, two places in turn. f->spr: bit 0 a copy, bit 1 which) */
	/* (docs/49: every frame now - the master makes the sprites' list from this copy in its wait loop) */
	{ static uint8_t ss_idx; uint32_t spr = 0;
	  {
	    /* (docs/44: only the entries with a row on the screen - the game parks the unused ones above or below it; the
	       test satconv's list makes. Up to V23 all 2 KB, 512 writes past the cache to RAM-L each frame. The words
	       copied: spr's high half) */
	    ss_idx ^= 1;
	    volatile uint32_t *d = (volatile uint32_t *)((GM_SSNAP + 0x800u * ss_idx) | 0x20000000u);
	    const uint16_t *sp = (const uint16_t *)(v33_mem + 0xf8000), *sctl = (const uint16_t *)(v33_mem + 0xf9000);
	    int n = (sctl[2] & 0xff) == 8 ? ((0x100 - sctl[0]) & 0xff) * 4 : 0x400, got = 0;
	    for (int offs = 0; offs < n;) {
	      uint16_t w = sp[offs]; int len = 4 << ((w >> 11) & 3), y0 = 384 - 16 - (w & 0x1ff) - 8, nrow = 1 << ((w >> 9) & 3);
	      if (offs + len > n) len = n - offs;
	      if (!(y0 <= -16 || y0 - 16 * (nrow - 1) >= 224)) { const uint32_t *s32 = (const uint32_t *)(sp + offs); for (int i = 0; i < len / 2; i++) d[got / 2 + i] = s32[i]; got += len & ~1; }
	      offs += len;
	    }
	    spr = 1u | (uint32_t)ss_idx << 1 | (uint32_t)got << 16;
	  }
	  f->spr = spr; }
	gm_frame_no = gm_frame_no + 1;              /* (through the cache, as it is read here: see WHERE) */
}
/* (docs/32) An interrupt the board could not give is not given here either. On the M92 a vblank comes 16.7 ms after
   the one before: never while that one's handler runs (3000:0964 opens the interrupts with its first instruction and
   is not made to be entered twice - it sets the display list, the palette, the sprite DMA). Here the program takes its
   vblank when it can: on time, right after the Saturn's blank, and the next blank is a frame away. A late frame takes
   it at any time of the Saturn's frame (the console: 6 % of them) - and a Saturn blank that came while the handler ran
   (or between this function's first line and vbl_taken) set irq_pend again: the handler's next interrupt point was
   given the frame's raster interrupts and a second vblank, inside the first. So: nothing while a vblank's handler runs
   (the V33's stack below where the vblank found it; gm_irq_done when its translation returns), and no vblank without
   a Saturn blank for it. -1: no interrupt (rt_run.c's v33_irq and the dispatcher go on); the blank held back is given
   at the wait loop or with the next blank. */
volatile uint32_t gm_logic;                   /* (the game's frames shown: below) */
volatile uint32_t gm_irq_held;                /* (interrupts not given by this rule: the menu's CREDITS page) */
void gm_irq_done(void) { if (in_vbl && (uint16_t)v33.w[SP] == vbl_sp) { in_vbl = 0; GATE_N(3); if (pub_pend) commit(); } }
void gm_commit(void) { if (pub_pend) commit(); }
int v33_irq_vector(void)
{
	WHERE(4);
	v33.irq_pend = 0; sp_in = 0;
#ifndef GM_NO_VBL_GATE
	if (in_vbl) {
		if ((int16_t)((uint16_t)v33.w[SP] - vbl_sp) < 0) { gm_irq_held++; GATE_N(0); GATE_AT(); WHERE(1); return -1; }
		in_vbl = 0; GATE_N(2);
		if (pub_pend) commit();
	}
#endif
	if (board.pending < 0) { if (!m92m_wait(&board)) board.pending = 0; }
#ifndef GM_NO_VBL_GATE
	if (board.pending == 0 && !vbl_due()) { board.pending = -1; gm_irq_held++; GATE_N(1); WHERE(1); return -1; }
#endif
	if (board.pending == 0) {
		if (pub_pend) commit();                    /* (a handler's end not seen: before the next frame's parts) */
		if (board.frames) publish();
#ifndef GM_COMMIT_LATE                          /* (docs/33: the frame given at the vblank, as up to V14 - at the handler's
		                                              end, GM_COMMIT_LATE, more of the demo's pictures were not MAME's) */
		if (pub_pend) commit();
#endif
		/* (docs/32: the game's own speed. The main loop adds one to the word at E0032 for each frame of the game it has
		   made; the vblank's handler takes one off and shows that frame - or, with none ready, shows the last one again:
		   the M92's slowdown. So a vblank given with a frame ready is a frame of the game shown: gm_logic counts them) */
		if ((int16_t)*(const uint16_t *)(v33_e + 0x32) > 0) gm_logic++;
		vbl_taken = gm_vbl;
		{ static uint8_t tk; if (++tk == 0) pg_tick(); }           /* (docs/35: every 256 frames the pieces' ages) */
		gm_frame_hook();
		in_vbl = 1; vbl_sp = (uint16_t)v33.w[SP];
	}
	int vec = m92m_vector(&board);
	if (vbl_due()) v33.irq_pend = 1;                               /* (a vblank still to give after a raster one) */
	WHERE(1);
	return vec;
}

/* (the stop report: read past the cache - the slave draws it too. gm_v33_dbg, docs/32: 0 the V33's IF, its interrupt
   hold and the interrupt asked for; 1 the word at E0032 (the frames the main loop is ahead), the interrupt
   controller's mask, the board's line chosen) */
#define GNC(p) ((uint32_t)(p) | 0x20000000u)
uint32_t gm_v33_psip(void) { return (uint32_t)*(volatile __typeof__(v33.s[0]) *)GNC(&v33.s[PS]) << 16 | *(volatile uint16_t *)GNC(&v33.ip); }
uint32_t gm_v33_sp(void) { return (uint32_t)*(volatile __typeof__(v33.s[0]) *)GNC(&v33.s[SS]) << 16 | (uint16_t)*(volatile __typeof__(v33.w[0]) *)GNC(&v33.w[SP]); }
uint32_t gm_v33_dbg(int k)
{
	if (k == 0) return (uint32_t)*(volatile uint8_t *)GNC(&v33.IF) << 16 | (uint32_t)*(volatile uint8_t *)GNC(&v33.no_int) << 8 | *(volatile uint8_t *)GNC(&v33.irq_pend);
	return (uint32_t)*(volatile uint16_t *)GNC(v33_e + 0x32) << 16 | (uint32_t)*(volatile uint8_t *)GNC(&board.pic_mask) << 8 | (uint8_t)*(volatile int *)GNC(&board.pending);
}
uint32_t gm_diag(int k) { return k == 0 ? board.frames : (uint32_t)v33.s[PS] << 16 | v33.ip; }
static int never(void) { return 0; }
void gm_run(void)
{
	extern volatile uint32_t gm_stat[16];
	m92m_reset(&board);
	*(volatile uint8_t *)0xfffffe16 = (uint8_t)((*(volatile uint8_t *)0xfffffe16 & ~3) | 2);   /* (the master's FRT at clock / 128: gm_spare) */
	gm_stat[7] = 3;
	/* (docs/35: the translated code outside the core is in the cart as a store; its cache is RAM-H from the program's
	   end to Jo's work area - build.sh's link script; the stack searched for return addresses ends at 0x060FFC00) */
	{ extern char pg_cache_lo[], pg_cache_hi[]; pg_stack_top = 0x060FFC00u; pg_init((uint32_t)pg_cache_lo, (uint32_t)pg_cache_hi); }
	v33_tables();
	gm_stat[7] = 4;
	v33_idle_ps = 0x3000; v33_idle_ip = 0x078c; v33_idle_ip2 = 0x070c;
	/* the V33's reset: PS FFFF, IP 0, MAME's flags */
	for (int i = 0; i < 8; i++) v33.w[i] = 0;
	v33.s[DS1] = 0; v33.s[PS] = 0xffff; v33.s[SS] = 0; v33.s[DS0] = 0; v33.ip = 0;
	v33.SignVal = 0; v33.AuxVal = 0; v33.OverVal = 0; v33.ZeroVal = 1; v33.CarryVal = 0; v33.ParityVal = 1;
	v33.TF = 0; v33.IF = 0; v33.DF = 0; v33.MF = 1; v33.no_int = 0; v33.irq_pend = 0;
	v33_unwind = 0; v33_resume = 0;
	v33_run(never);
}
