/* main.c - R-Type Leo Saturn, the game build (docs/18). The master SH-2 runs the translated V33 program (glue.c,
   shgen.py's code: hot functions in RAM-H, the rest in the cart), the slave SH-2 draws its picture: each frame the
   master hands over at the vblank (the ports of each raster part) is turned into VDP1 / VDP2 data by
   tools/pic/satconv.c, from the V33's own VRAM, palette and sprite RAM (docs/15-16).
   Jo Engine boots and reads the files (PRG.BIN, COLD.BIN, G.BIN: game data, the kit only - tools/game/pack_game.py);
   then the video chips and the interrupts are ours. */
#include <jo/jo.h>
#include "game.h"
#include "pg.h"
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

#define GM_STACK_LOW 0x060FDC00u                   /* (the master's stack's lowest address: build.sh's link script) */                         /* (the loading screen, the stop report) */
#define SCELL 0x20000
#define VT_AT(t) ((t) ? 0x8000 : 48)                  /* (a list's first word in VDP1 VRAM: 0x00060, 0x10000) */
#define VT_LINK(t) ((uint16_t)((t) ? 0x2000 : 0x000C))   /* (its address / 8) */
#define SPLIT_ADJ 1
#ifndef GM_SPLIT_EARLY
#define GM_SPLIT_EARLY 1                         /* (0, a test: NBG2's split written in the blank before its line, as it was - docs/31) */
#endif

volatile uint32_t gm_stat[16] __attribute__((used));
#ifdef SPRPROF
volatile uint32_t gm_sprprof[16] __attribute__((used));   /* (a test build: the sprites' parts, run totals in ticks - docs/26) */
#endif    /* (figures for Ymir's runner and the screen) */

/* ---- interrupts (the master's) */
/* (the SCU's mask written back as each handler ends, from the Boot ROM's copy - Jo Engine's way, so that what the
   Boot ROM's own functions enable stays. docs/32: the blank, the blank's end, timer 0 and the SMPC never masked by it,
   whatever the copy says: V13 on the console ended with the blank's interrupt gone and the program waiting for it) */
#define GM_INTS ((1u << 0) | (1u << 1) | (1u << 3) | (1u << 7))
/* (docs/33, the SH7604 manual 5.7: a write that changes an interrupt's request goes through the write buffer - a read of the
   device after it, then an instruction or more before the RTE, or the old request can be taken again. The mask written
   here is the one that stands, as a rule; a read of the SCU - its status register, read-only - and two instructions follow.) */
#define SCU_IMS_RESTORE() do { *(volatile uint32_t *)0x25FE00A0 = *(volatile uint32_t *)0x06000348 & ~GM_INTS; \
	(void)*(volatile uint32_t *)0x25FE00A4; __asm__ volatile ("nop\n\tnop"); } while (0)
static volatile uint16_t nbg2_x[2], nbg2_y[2], nbg2_mp[2]; static volatile int nbg2_split, nbg2_early;   /* (the slave's, but nbg2_early) */
static volatile uint16_t t0_x, t0_y, t0_mp; static volatile int t0_split;   /* (the master's own copy for the timer, taken at the blank) */
#define N2(v) (*(volatile uint16_t *)NC(&(v)))
#ifdef LAG_TEST                                   /* (a test, docs/32: a second blank a frame, at line LAG_TEST - the program always late, its
                                                     vblank taken at any time of the Saturn's frame, as on the console) */
static volatile uint8_t lag_only;
#endif
#ifdef T0_DEBUG
volatile uint32_t gm_t0dbg[8] __attribute__((used));
#endif
void __jo_smpc_vblank_in(void);
void jo_get_inputs_vblank(void);
void __jo_input_frame_start(void);
/* (docs/33, the SMPC manual 2.2: no command to the SMPC in the 300 us after V-BLANK-IN - it is at its own tasks. Jo's
   request for the pads was made in the blank's handler, some tens of us after it; Sega's own library makes it in the
   V-BLANK-OUT interrupt (SBL's PER_LGetPer), 1.4 ms after the blank began: here too now.) */
static void __attribute__((interrupt_handler)) vblank_out(void) { __jo_smpc_vblank_in(); SCU_IMS_RESTORE(); }
static void report(int who, int why);
/* ---- the CPU's exceptions and where a CPU stands (docs/32). V13 on the console: the master stopped with its
   interrupts dead (the blank count stood) - an exception (the Boot ROM's handler stands with the interrupts masked) or
   a loop with them masked. An illegal instruction (4), one in a delay slot (6), an address error (9, 10): each CPU's
   vector, PC, SR, PR, SP and R0-R14 kept (gm_exc), the CPU then stands with its interrupts masked and the other one
   draws the report. And the master with no exception and no blank: the slave asks the SMPC for an NMI (NMIREQ), the
   one interrupt no mask holds - its entry (vector 11) keeps the same, and the report says where the master was. The
   NMI otherwise (the reset button) goes to the Boot ROM's handler as before. */
volatile uint32_t gm_exc[2][20] __attribute__((used, externally_visible));
volatile uint32_t gm_nmi_probe __attribute__((used, externally_visible)), gm_nmi_old __attribute__((used, externally_visible));
void gm_exc_m4(void); void gm_exc_m6(void); void gm_exc_m9(void); void gm_exc_m10(void); void gm_exc_nmi(void);
void gm_exc_s4(void); void gm_exc_s6(void); void gm_exc_s9(void); void gm_exc_s10(void);
__asm__(".text\n.align 2\n"
        ".global _gm_exc_m4, _gm_exc_m6, _gm_exc_m9, _gm_exc_m10, _gm_exc_nmi, _gm_exc_s4, _gm_exc_s6, _gm_exc_s9, _gm_exc_s10\n"
        "_gm_exc_m4:\n\tmov.l r0,@-r15\n\tmov.l r1,@-r15\n\tmov.l 1f,r1\n\tbra 9f\n\tmov #4,r0\n"
        "_gm_exc_m6:\n\tmov.l r0,@-r15\n\tmov.l r1,@-r15\n\tmov.l 1f,r1\n\tbra 9f\n\tmov #6,r0\n"
        "_gm_exc_m9:\n\tmov.l r0,@-r15\n\tmov.l r1,@-r15\n\tmov.l 1f,r1\n\tbra 9f\n\tmov #9,r0\n"
        "_gm_exc_m10:\n\tmov.l r0,@-r15\n\tmov.l r1,@-r15\n\tmov.l 1f,r1\n\tbra 9f\n\tmov #10,r0\n"
        "_gm_exc_nmi:\n\tmov.l r0,@-r15\n\tmov.l r1,@-r15\n\tmov.l 3f,r1\n\tmov.l @r1,r0\n\ttst r0,r0\n\tbf 8f\n"
        "\tmov.l 4f,r1\n\tmov.l @r1,r0\n\tmov.l @r15+,r1\n\tjmp @r0\n\tmov.l @r15+,r0\n"      /* (not asked for: the Boot ROM's) */
        "8:\tmov.l 1f,r1\n\tbra 9f\n\tmov #11,r0\n"
        "_gm_exc_s4:\n\tmov.l r0,@-r15\n\tmov.l r1,@-r15\n\tmov.l 2f,r1\n\tbra 9f\n\tmov #4,r0\n"
        "_gm_exc_s6:\n\tmov.l r0,@-r15\n\tmov.l r1,@-r15\n\tmov.l 2f,r1\n\tbra 9f\n\tmov #6,r0\n"
        "_gm_exc_s9:\n\tmov.l r0,@-r15\n\tmov.l r1,@-r15\n\tmov.l 2f,r1\n\tbra 9f\n\tmov #9,r0\n"
        "_gm_exc_s10:\n\tmov.l r0,@-r15\n\tmov.l r1,@-r15\n\tmov.l 2f,r1\n\tbra 9f\n\tmov #10,r0\n"
        "\t.align 2\n1:\t.long _gm_exc + 0x20000000\n2:\t.long _gm_exc + 0x20000050\n3:\t.long _gm_nmi_probe + 0x20000000\n4:\t.long _gm_nmi_old\n"
        /* r0 the vector, r1 the record (written past the cache); on the stack r1, r0, PC, SR */
        "9:\tmov.l r0,@r1\n"
        "\tmov.l @(8,r15),r0\n\tmov.l r0,@(4,r1)\n"
        "\tmov.l @(12,r15),r0\n\tmov.l r0,@(8,r1)\n"
        "\tsts pr,r0\n\tmov.l r0,@(12,r1)\n"
        "\tmov r15,r0\n\tadd #16,r0\n\tmov.l r0,@(16,r1)\n"
        "\tmov.l @(4,r15),r0\n\tmov.l r0,@(20,r1)\n"
        "\tmov.l @r15,r0\n\tmov.l r0,@(24,r1)\n"
        "\tmov.l r2,@(28,r1)\n\tmov.l r3,@(32,r1)\n\tmov.l r4,@(36,r1)\n\tmov.l r5,@(40,r1)\n\tmov.l r6,@(44,r1)\n"
        "\tmov.l r7,@(48,r1)\n\tmov.l r8,@(52,r1)\n\tmov.l r9,@(56,r1)\n\tmov.l r10,@(60,r1)\n"
        "\tadd #64,r1\n\tmov.l r11,@r1\n\tmov.l r12,@(4,r1)\n\tmov.l r13,@(8,r1)\n\tmov.l r14,@(12,r1)\n"
        "\tmov #-16,r0\n\textu.b r0,r0\n\tldc r0,sr\n"
        "7:\tbra 7b\n\tnop\n");
/* The master's place when the blank's interrupt came (docs/31): the vector's entry stores the interrupted PC and PR,
   then goes on to vblank_in. The stop report shows the last two blanks' - where the master's SH-2 is when it stands. */
volatile uint32_t gm_mpc[2];
volatile uint32_t gm_speed, gm_speed_min;
uint8_t gm_speed_hist[1024] __attribute__((used)), gm_load_hist[1024] __attribute__((used)), gm_gc_hist[1024] __attribute__((used)); uint32_t gm_speed_n __attribute__((used));   /* (and the KB of pieces loaded, the times the cache was gone through)*/
/* (docs/32, two tests of where the console's time goes, set on the menu's CREDITS page with X: bit 0 - the slave waits
   with pauses between its looks at the master's words (each look is a bus access past the cache, and the two CPUs
   share the bus); bit 1 - the slave makes a picture of every second frame only) */
volatile uint32_t gm_test;
volatile uint32_t gm_spr_kept;               /* (pictures drawn with the sprite list before: the builder was at work - docs/33) */
#define QUIET() do { if (*(volatile uint32_t *)NC(&gm_test) & 1) for (int q_ = 0; q_ < 64; q_++) __asm__ volatile ("nop"); } while (0)
volatile uint32_t gm_mpr __attribute__((used, externally_visible)), gm_mpc_now __attribute__((used, externally_visible));   /* (named in the assembly only: kept through LTO) */
void gm_vbl_entry(void);
__asm__(".text\n.align 2\n.global _gm_vbl_entry\n_gm_vbl_entry:\n"
        "\tmov.l r0,@-r15\n\tmov.l r1,@-r15\n"
        "\tmov.l @(8,r15),r0\n\tmov.l 1f,r1\n\tmov.l r0,@r1\n"        /* (the interrupted PC) */
        "\tsts pr,r0\n\tmov.l 2f,r1\n\tmov.l r0,@r1\n"
        "\tmov.l @r15+,r1\n\tmov.l 3f,r0\n\tjmp @r0\n\tmov.l @r15+,r0\n"
        "\t.align 2\n1:\t.long _gm_mpc_now\n2:\t.long _gm_mpr\n3:\t.long _vblank_in\n");
void __attribute__((interrupt_handler, used, externally_visible)) vblank_in(void)
{
	gm_mpc[1] = gm_mpc[0]; gm_mpc[0] = gm_mpc_now;
	{ /* the slave stood 3 s (its pictures stand while the program's frames go on) or the master did: the report */
	  static uint32_t pic, pic_v, fr, fr_v, rep_v; uint32_t p = *(volatile uint32_t *)NC(&gm_stat[1]), f = gm_frame_no, w = gm_where_m;   /* (the slave's count: past the cache - docs/33) */
	  if (p != pic) { pic = p; pic_v = gm_vbl; }
	  if (f != fr) { fr = f; fr_v = gm_vbl; }
	  /* (docs/36: the menu open - 7 - or the disc read for a piece - 8: the game stands on purpose, and the time it stood
	     is not counted after. V16 on the console: the report at every leaving of the menu that had been open 3 s) */
	  if (w >= 7) { pic_v = fr_v = gm_vbl; }
	  if (f > 600 && p && w < 7 && gm_vbl - rep_v > 60) {
	    if (gm_vbl - pic_v > 180 && gm_vbl - fr_v < 60) { rep_v = gm_vbl; report(1, 4); }
	    else if (gm_vbl - fr_v > 300) { rep_v = gm_vbl; report(0, 5); } } }   /* (5 s: the slave's own report comes at 3) */
	gm_vblank();                              /* (glue.c: the M92's vblank, taken at the program's next interrupt point) */
	/* (docs/32: the game's frames shown a second (glue.c gm_logic) - over each 64 blanks of play, and the least of them;
	   the menu's CREDITS page) */
	{ static uint32_t f0, n; extern volatile uint32_t gm_logic;
	  if (gm_where_m >= 7 || gm_frame_no < 600) { n = 0; f0 = gm_logic; }
	  else if (++n == 64) { uint32_t sp = (gm_logic - f0) * 60 / 64; gm_speed = sp; if (!gm_speed_min || sp < gm_speed_min) gm_speed_min = sp; n = 0; f0 = gm_logic;
	                        { static uint32_t b0, g0; uint32_t kb = (pg_stat.bytes - b0) >> 10; b0 = pg_stat.bytes; gm_load_hist[gm_speed_n & 1023] = (uint8_t)(kb > 255 ? 255 : kb);
	                          gm_gc_hist[gm_speed_n & 1023] = (uint8_t)(pg_stat.gc - g0); g0 = pg_stat.gc; }
	                        gm_speed_hist[gm_speed_n++ & 1023] = (uint8_t)sp; } }   /* (each span's speed: the runs in Ymir read them, pgrun.py) */
	gm_stat[8] = gm_vbl; gm_stat[9] = gm_diag(0); gm_stat[10] = gm_fallbacks; gm_stat[11] = gm_diag(1); gm_stat[12] = gm_frame_no;
	/* (docs/33: NBG2's words are the slave's, written past its cache - read here past the master's: through the cache the
	   master could keep an old line of them, the SH7604 manual 8.4.3 / 8.5.3; and all six read once, the timer's two kept) */
	{ uint16_t x0 = N2(nbg2_x[0]), y0 = N2(nbg2_y[0]), m0 = N2(nbg2_mp[0]);
	  t0_x = N2(nbg2_x[1]); t0_y = N2(nbg2_y[1]); t0_mp = N2(nbg2_mp[1]); t0_split = *(volatile int *)NC(&nbg2_split);
	  VDP2_REG(0x090) = x0; VDP2_REG(0x092) = y0; VDP2_REG(0x048) = m0; VDP2_REG(0x04A) = m0; }
	if (t0_split) { nbg2_early = GM_SPLIT_EARLY && t0_split + SPLIT_ADJ > 2; SCU_T0C = (uint32_t)(t0_split + SPLIT_ADJ - nbg2_early); SCU_T1MD = 1; }
	else SCU_T1MD = 0;                         /* (no split: no timer - it went on firing at the last split's line, docs/32) */
#ifdef LAG_TEST
	lag_only = !t0_split; if (lag_only) { SCU_T0C = LAG_TEST; SCU_T1MD = 1; }
#endif
	jo_get_inputs_vblank();
	SCU_IMS_RESTORE();
}
/* NBG2's split (docs/31). VDP2 takes a scroll written in a blank at the line that follows. The interrupt used to come
   at the blank before the split's line and the write was made as soon as the handler got there - on the console at
   times too late for that blank, ~300 cycles long: the layer below the split a line down. Now the timer fires a line
   earlier and the handler waits in a loop for the split's own blank to begin: the writes are a few instructions after
   it, with no interrupt to enter first. (Not written earlier, in the line itself: where in a line VDP2 takes the
   registers is not known, and Ymir draws a line at its end.) */
#define VDP2_TVSTAT (*(volatile uint16_t *)0x25F80004)
#define VDP2_VCNT (*(volatile uint16_t *)0x25F8000A)
static void __attribute__((interrupt_handler)) timer0(void)
{
#ifdef LAG_TEST
	if (gm_frame_no > 700) gm_vblank();
	if (lag_only) { SCU_IMS_RESTORE(); return; }
#endif
	uint16_t x = t0_x, y = t0_y, mp = t0_mp;
	if (nbg2_early) {
		int t = 600; while ((VDP2_TVSTAT & 4) && --t) { }       /* (out of the blank the timer fired in) */
		t = 2400; while (!(VDP2_TVSTAT & 4) && --t) { }         /* (the line before the split's, to its blank) */
	}
	VDP2_REG(0x092) = y; VDP2_REG(0x090) = x; VDP2_REG(0x048) = mp; VDP2_REG(0x04A) = mp;
#ifdef T0_DEBUG                                  /* (a test: the timer's interrupts, the split's line) */
	{ extern volatile uint32_t gm_t0dbg[8]; gm_t0dbg[4]++; gm_t0dbg[5] = (uint32_t)t0_split; }
#endif
	SCU_IMS_RESTORE();
}
void __jo_core_set_interrupt_handler(const unsigned int vector, void (*handler)(void));
void __jo_core_enable_scu_interrupts(const unsigned int mask);

static void vdp_init(void)
{
	VDP2_REG(0x000) = 0x8010;                 /* TVMD: display on, 320 x 240 */
	VDP2_REG(0x00E) = 0x0300;                 /* RAMCTL: colour RAM mode 0, VRAM A and B in halves */
	/* (docs/33, the VDP2 manual 3.3 "Read/Write Access by the CPU": for VRAM in two banks the CPU's timing must be in both
	   banks' registers, and the timing before the first of them "no access" in both. Up to V14: A0 4567 EEEE, A1 4567 EEEE,
	   B0 0123 EEEE, B1 EEEE EEEE - the CPU's run began right after a display read, and B1 let the CPU in while B0's names
	   were read. Now: the cells' reads in A0 and the names' in B0 at T0-T3, T4 no access everywhere, the CPU at T5-T7 in
	   all four; A1 and B1 hold nothing the cycle reads - no access at T0-T3.) */
	static const uint16_t cyc[8] = { 0x4567, 0xFEEE, 0xFFFF, 0xFEEE, 0x0123, 0xFEEE, 0xFFFF, 0xFEEE };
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
	VDP2_REG(0x0E0) = 0x0020;                 /* (docs/45: SPCLMD - a sprite pixel with bit 15 set is RGB: the diagnostics' text; the game's never set it) */ VDP2_REG(0x0E2) = 0; VDP2_REG(0x0E4) = 0; VDP2_REG(0x0E6) = 0; VDP2_REG(0x0E8) = 0;
	VDP2_REG(0x0EA) = 0x0009; VDP2_REG(0x0EC) = 0; VDP2_REG(0x0EE) = 0;   /* (SFPRMD, special priority: NBG0 per character - PF1's group 2, docs/31 - NBG1 per dot) */
	VDP2_REG(0x0F0) = 0x0205;   /* (docs/46: sprite register 0 over everything, 1 the normal - satconv's bit 14 set for a normal sprite; an RGB pixel - SCREEN DIAGS - takes register 0) */ VDP2_REG(0x0F2) = 0; VDP2_REG(0x0F4) = 0; VDP2_REG(0x0F6) = 0;
	VDP2_REG(0x0F8) = 0x0202; VDP2_REG(0x0FA) = 0x0204; VDP2_REG(0x0FC) = 0;
	for (int o = 0x100; o <= 0x11E; o += 2) VDP2_REG(o) = 0;
	VDP1_REG(0x00) = 0; VDP1_REG(0x02) = 0; VDP1_REG(0x04) = 2;
	VDP1_REG(0x06) = 0; VDP1_REG(0x08) = 0; VDP1_REG(0x0A) = (uint16_t)(40 << 9 | 240);
	volatile uint16_t *c = (volatile uint16_t *)VDP1_VRAM;
	for (int i = 0; i < 16 * 4; i++) c[i] = 0;
	c[0] = 0x0009; c[10] = 319; c[11] = 239;
	c[16] = 0x0008; c[16 + 6] = 0; c[16 + 7] = 0; c[16 + 10] = 319; c[16 + 11] = 239;
	c[32] = 0x100A; c[33] = VT_LINK(0); c[32 + 6] = 0; c[32 + 7] = 0;   /* (local coordinates, then on to a list: docs/32) */
	c[48] = 0x8000; c[VT_AT(1)] = 0x8000;
	for (int i = 0; i < 0x30000 / 4; i++) ((volatile uint32_t *)VDP2_VRAM)[i] = 0;   /* (cell 0 blank; not 0x30000-0x3FFFF: G3.BIN, read before - docs/25) */
	for (int i = 0x40000 / 4; i < 0x60000 / 4; i++) ((volatile uint32_t *)VDP2_VRAM)[i] = 0;
	__jo_core_set_interrupt_handler(4, gm_exc_m4); __jo_core_set_interrupt_handler(6, gm_exc_m6);      /* (docs/32) */
	__jo_core_set_interrupt_handler(9, gm_exc_m9); __jo_core_set_interrupt_handler(10, gm_exc_m10);
	{ uint32_t vbr; __asm__ volatile ("stc vbr,%0" : "=r"(vbr)); gm_nmi_old = ((volatile uint32_t *)vbr)[11]; }
	__jo_core_set_interrupt_handler(11, gm_exc_nmi);
	__jo_core_set_interrupt_handler(0x40, gm_vbl_entry);
	__jo_core_set_interrupt_handler(0x41, vblank_out);
	__jo_core_set_interrupt_handler(0x43, timer0);
	__jo_core_enable_scu_interrupts((1 << 0) | (1 << 1) | (1 << 3) | (1 << 7));
}

/* The slave's cache purged (docs/33). Up to V14 the purge bit was set with the cache on. The SH7604 hardware manual,
   8.4.6: "When the cache is enabled, instruction reads are performed from the cache even during writing to CCR ... To
   do a proper purge, write 0 to CCR's CE bit, then disable the cache and purge" - its own sample: CCR saved, 0 written,
   a dummy read, the purge bit written, then the cache on again. A purge that goes wrong leaves lines that are not
   memory's; the slave reads its pointers and the V33's memory through that cache. */
void gm_purge(void);
__asm__(".text\n.align 2\n.global _gm_purge\n_gm_purge:\n"
        "\tmov.l 1f,r1\n\tmov.b @r1,r2\n"                  /* CCR as it is */
        "\tmov #0,r0\n\tmov.b r0,@r1\n\tmov.b @r1,r0\n"    /* the cache off; a dummy read */
        "\tmov #16,r0\n\tmov.b r0,@r1\n\tmov.b @r1,r0\n"   /* the purge, the cache off; a dummy read */
        "\tmov.b r2,@r1\n\tmov.b @r1,r0\n"                  /* the cache on again as it was */
        "\trts\n\tnop\n\t.align 2\n1:\t.long 0xfffffe92\n");
/* The names a picture changes (docs/33). satconv wrote them into the VDP2 name tables as it converted, a frame before
   the picture's registers, line tables and colours take effect (they are kept a blank, to go with VDP1's sprites -
   docs/31). Where the game changes a whole screen, that frame showed the new names with the old colours and scroll: one
   grey frame before the title's logo, the logo smeared and LEO as bars a second later (the consoles' captures; Ymir
   frame 2682 of V14's build shows the grey one too - MAME has none). Now a picture's names go to a list (VDP1 VRAM
   0x70800, two lists of 3,072) and are written with its registers, in that blank. A picture with more names than the
   list holds is written as before and its registers at once: one part-frame of mixed picture, not a whole one. */
/* (docs/40: 4,096 a list, at 0x60000 - the tiles' index was there, now in RAM-H. Area 3's demo changes 3,567 names in one
   picture: over 3,072 the last 500 went into the tables as they were made, under the old registers) */
#define NL_AT 0x60000
#define NL_MAX 4096
#define NLOG(k) ((volatile uint32_t *)(VDP1_VRAM + NL_AT + (k) * NL_MAX * 8))
static uint32_t nl_n[2]; static uint8_t nl_cur, nl_big;
static uint16_t nl_seg[2][5];                   /* (where each layer's names start in a list: nl_flush) */
volatile uint32_t gm_nl_big;                    /* (pictures with more names than a list: the menu's CREDITS page) */
/* (docs/40) A list is written a layer's 48 names at a time, the four layers in turn: satconv makes a layer's names
   from the top of the screen down, so the writes go down the screen on all layers together. A whole screen of names
   takes longer than a blank - one layer after the other, the last layer's names were written with the raster already
   past them: a frame with that layer's upper part old (area 3's demo, the end of its long picture). */
static void nl_flush(int k)
{
	volatile uint32_t *l = NLOG(k); uint32_t n = nl_n[k];
	if (n <= 512) for (uint32_t i = 0; i < n; i++, l += 2) *(volatile uint32_t *)l[0] = l[1];
	else {
		uint32_t at[4], end[4], left = n;
		for (int j = 0; j < 4; j++) { at[j] = nl_seg[k][j]; end[j] = nl_seg[k][j + 1]; }
		if (at[0] != 0 || end[3] != n || end[0] != at[1] || end[1] != at[2] || end[2] != at[3]) { at[0] = 0; end[0] = n; at[1] = end[1] = at[2] = end[2] = at[3] = end[3] = n; }   /* (not four runs: as one) */
		while (left) for (int j = 0; j < 4; j++) {
			uint32_t e = at[j] + 48 < end[j] ? at[j] + 48 : end[j];
			volatile uint32_t *q = l + 2 * at[j];
			for (uint32_t i = at[j]; i < e; i++, q += 2) *(volatile uint32_t *)q[0] = q[1];
			left -= e - at[j]; at[j] = e;
		}
	}
	nl_n[k] = 0; for (int j = 0; j < 5; j++) nl_seg[k][j] = 0;
}
void gm_name_put(uint32_t *p, uint32_t v)
{
	if (nl_big) { *(volatile uint32_t *)p = v; return; }
	if (nl_n[nl_cur] == NL_MAX) { nl_flush(nl_cur ^ 1); nl_flush(nl_cur); nl_big = 1; gm_nl_big++; *(volatile uint32_t *)p = v; return; }
	uint32_t i = nl_n[nl_cur]++;
	/* (the layer by the name's place: the maps are 16 KB each from VDP2 VRAM 0x40000, two a layer; a layer's names
	   come together, NBG0's first - the starts of the layers after it move up with each name) */
	{ uint32_t nb = ((uint32_t)p >> 15) & 3; uint16_t *sg = nl_seg[nl_cur]; for (uint32_t j = nb + 1; j < 5; j++) sg[j] = (uint16_t)(i + 1); }
	volatile uint32_t *l = NLOG(nl_cur) + 2 * i; l[0] = (uint32_t)p; l[1] = v;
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
/* ---- the picture's upload (docs/31). VDP1 shows a list a frame after it is written: it draws into the buffer shown
   next. So a picture's VDP2 part - the scroll tables and registers, the layers on and off, the colours - is kept here
   for a blank and written at the next one: the sprites and the layers of one picture are on the screen together (they
   were a frame apart: the sprites behind). NBG2's scroll goes through the master's blank interrupt, which is that
   blank later by itself.
   The order in a blank: what must be in before the display starts first - NBG3's scroll registers (VDP2 takes a scroll
   written after the picture began as that line's: the layer some lines down for a frame), the layers on and off,
   VDP1's list (drawn from the blank's end); then the line scroll tables, read a line at a time far behind the writes;
   the colours last, ~20,000 cycles - late, a frame's first lines keep the old ones. (The colours were first: with
   every part to write an upload is ~45,000 cycles, the blank ~41,000.) */
/* (kept of a picture, a layer: its raster parts - satconv's lpart: first line, last line, map, X, Y at the first line -
   and how many lines are on. The line scroll tables are two a layer in VRAM: a picture's is written at once to the one
   not shown, and shown - the table's address - at the next blank. The colours are kept as read.) */
static struct { uint8_t lchg, np, flip; int16_t non; int16_t part[8][5]; } PV[4];
static uint16_t pv_sfpr = 0x0009;
static uint8_t lt_show[2];                      /* (which of a layer's two tables holds the newest lines: LST + 0x800 * it) */
static volatile uint8_t pv_on; static uint32_t pv_vbl;
/* The colours (docs/33). MAME shows a frame's picture with the palette as the frame after it ends (tools/pic/m92ref.cpp's
   rule). Up to V14 the palette was read from the V33's memory as it stood at a picture's upload - while the master, in
   its vblank's handler, could be writing the next one. Now the master keeps a copy of the palette as each of its frames
   ends (glue.c publish), in two places in turn, and names it in the frame with the frame's number; here, in a blank,
   the colours for the picture shown from that blank on - frame pal_for - are frame pal_for + 1's copy: whole, of one
   moment, and the one MAME uses. Not there yet (the game a frame late): the colours stay, and the next blank asks again. */
static uint32_t up_frame, pv_frame, pal_for, ps_seq_done;   /* (the frame being made, the kept part's, the one shown) */ static uint8_t pal_dirty = 1; static volatile uint8_t ps_stop;
static uint16_t back_want, back_now; static uint32_t back_at;
static void back_tick(void)
{
	if (back_want != back_now && *(volatile uint32_t *)NC(&gm_vbl) - back_at >= 20) { *(volatile uint16_t *)(VDP2_VRAM + BACKC) = back_want; back_now = back_want; }
}
static void pal_apply(void)
{
	back_tick();
	if (*(volatile uint8_t *)NC(&ps_stop)) return;          /* (the stop report's own colours stand) */
#ifndef PAL_LAG
#define PAL_LAG 1
#endif
	uint32_t g = *(volatile uint32_t *)NC(&gm_frame_no), want = pal_for + PAL_LAG;
	if (g < want) return;
	uint32_t p = g >= want + 2 ? g : want;                  /* (two frames on: its place holds a later frame's - the newest then) */
	const volatile struct gm_frame *fr = (const volatile struct gm_frame *)NC(&gm_frames[p & 1]);
	if (fr->no != p) return;
	uint32_t seq = fr->pal_seq, idx = fr->pal_idx & 1;
	if (!seq || (seq == ps_seq_done && !pal_dirty)) return;
	const volatile uint32_t *mark = (const volatile uint32_t *)NC(GM_PSNAP + 0x1000u + 4 * idx);
	if (*mark != seq) return;
	/* (its 128 cache lines purged one by one - the associative purge area - then read through the cache: a read without
	   the cache costs ~60 cycles a word) */
	uint32_t at = GM_PSNAP + 0x800u * idx;
	/* (docs/46: only the pieces that differ from the copy before, when that is the copy the colour RAM holds - and piece
	   0, colour 0 the back screen's) */
	uint32_t mask = (seq == ps_seq_done + 1 && !pal_dirty) ? (fr->pal_mask | 1u) : 0xffffffffu;
	{ uint32_t bit = 1; for (uint32_t a = at; a < at + 0x800u; a += 64, bit <<= 1) if (mask & bit) {
		*(volatile uint32_t *)(0x40000000u | a) = 0; *(volatile uint32_t *)(0x40000000u | (a + 16)) = 0;
		*(volatile uint32_t *)(0x40000000u | (a + 32)) = 0; *(volatile uint32_t *)(0x40000000u | (a + 48)) = 0; } }
	const uint32_t *pal = (const uint32_t *)at;
	/* (docs/36: V16 on the console - dots on the picture's first two lines every 32 frames and in every fade. A write
	   to the colour RAM while the picture is drawn shows as a dot, and all 1,024 colours were written at each copy, the
	   last of them after the blank's end. Now only the colours that changed are written (cram_sh: what the colour RAM
	   holds), and none outside the blank - its last two lines kept clear; what is left is written in the next one) */
	static uint32_t cram_sh[512];
	{ uint16_t b = (uint16_t)(pal[0] >> 16) & 0x7fff;
	  if (b != back_want) {
		uint32_t vb = *(volatile uint32_t *)NC(&gm_vbl); int lit = 0;
		if (pal_dirty != 1) for (int i = 0; i < 512; i++) if (cram_sh[i] & 0x7fff7fffu) lit++;   /* (only out of a screen faded to black: under 16 colours lit) */
		back_at = (b != 0 && back_now == 0 && lit < 16) ? vb : vb - 20; back_want = b;
	  }
	  back_tick();
	  if (back_want != back_now) return; }     /* (and the other colours wait with it: the new scene's colours on the old scene's names were the rest of the flash) */
	if (pal_dirty == 1) { for (int i = 0; i < 512; i++) cram_sh[i] = 0xffffffffu; pal_dirty = 2; }
	int whole = 1, nw = 0;
	{ uint32_t bit = 1;
	  for (int ch = 0; ch < 32 && whole; ch++, bit <<= 1) {
		if (!(mask & bit)) continue;                   /* (a piece as it was) */
		for (int i = 16 * ch; i < 16 * ch + 16; i++) {
			uint32_t w = pal[i] & 0x7fff7fffu;
			if (w == cram_sh[i]) continue;
			if (!(nw++ & 3)) { uint16_t st = VDP2_TVSTAT; unsigned ln = (VDP2_VCNT >> 1) & 0x1ffu; if (!(st & 8) || ln >= 261) { whole = 0; break; } }   /* (TVSTAT read: the counters latched; VCNT bits 9-1: the line) */
			VDP2_CRAM[2 * i] = (uint16_t)(w >> 16); VDP2_CRAM[2 * i + 1] = (uint16_t)w; cram_sh[i] = w;
		}
	  } }
	/* (docs/41: the back screen's colour, the M92's colour 0. As BEST PILOTS gives way to the title the game sets it grey
	   a frame before the title's black layer covers it: one grey frame on the board (MAME's 3836), two on the console,
	   the layers coming a picture later - the owner: "an annoying set of flashes". A colour that comes after black
	   is shown when it has stood 20 blanks: back_tick) */
	if (whole && *mark == seq) { ps_seq_done = seq; pal_dirty = 0; }   /* (written over meanwhile - the master two frames on: again at the next blank) */
}
int gm_pv_on(void) { return *(volatile uint8_t *)NC(&pv_on); }   /* (menu.c: its colours go in after the kept part is written) */
#define MP4(i) ((uint16_t)((i) | (i) << 8))
static void pv_pattern(int n, uint8_t *on)      /* a layer's lines on, from its parts */
{
	for (int k = 0; k < SC_LINES; k++) on[k] = 0;
	for (int i = 0; i < PV[n].np; i++) for (int k = PV[n].part[i][0]; k <= PV[n].part[i][1]; k++) on[k] = 1;
}
static void vdp2_regs(void)
{
	if (PV[3].lchg && PV[3].np) {
		const int16_t *q = PV[3].part[0];
		VDP2_REG(0x094) = (uint16_t)(q[3] & 511); VDP2_REG(0x096) = (uint16_t)((q[4] - q[0]) & 511);
		VDP2_REG(0x04C) = MP4(MAP_INDEX(3, q[2])); VDP2_REG(0x04E) = MP4(MAP_INDEX(3, q[2]));
	}
	for (int n = 0; n < 2; n++) if (PV[n].flip) {
		uint32_t a = (uint32_t)(n ? LST1 : LST0) + 0x800u * lt_show[n];
		VDP2_REG(0x0A0 + 4 * n) = (uint16_t)(a >> 17); VDP2_REG(0x0A2 + 4 * n) = (uint16_t)((a >> 1) & 0xFFFE);
		PV[n].flip = 0;
	}
	/* the layers' lines the M92 had off (a playfield disabled for a raster part or a whole frame - the title's PF2):
	   a layer with none on is switched off (BGON); one with some off is hidden on those lines by a line window (two
	   windows: up to two such patterns a picture) */
	if (PV[0].lchg || PV[1].lchg || PV[2].lchg || PV[3].lchg) {
		static uint8_t wpat[2][SC_LINES], wvalid[2], pat[2][SC_LINES];
		uint16_t bgon = 0x0800, wctl[4] = { 0, 0, 0, 0 }; int used = 0;
		for (int n = 0; n < 4; n++) {
			int non = PV[n].non;
			if (!non) continue;
			bgon |= (uint16_t)(1 << n);
			if (non == SC_LINES) continue;
			static uint8_t on[SC_LINES];
			pv_pattern(n, on);
			int w = -1;
			for (int j = 0; j < used; j++) { int same = 1; for (int k = 0; k < SC_LINES && same; k++) same = pat[j][k] == on[k]; if (same) w = j; }
			if (w < 0 && used < 2) { w = used++; for (int k = 0; k < SC_LINES; k++) pat[w][k] = on[k]; }
			if (w < 0) continue;                       /* (a third pattern: shown on all lines) */
			wctl[n] = w ? 0x08 : 0x02;
			int same = wvalid[w]; for (int k = 0; k < SC_LINES && same; k++) same = wpat[w][k] == on[k];
			if (!same) {
				volatile uint32_t *t = (volatile uint32_t *)(VDP2_VRAM + (w ? LWT1 : LWT0));
				for (int k = 0; k < 240; k++) t[k] = k < SC_LINES && !on[k] ? 0x0000027Fu : 0x0000FFFEu;   /* (start 0, end 639 / empty) */
				for (int k = 0; k < SC_LINES; k++) wpat[w][k] = on[k];
				wvalid[w] = 1;
			}
		}
		VDP2_REG(0x020) = bgon; VDP2_REG(0x0D0) = (uint16_t)(wctl[0] | wctl[1] << 8); VDP2_REG(0x0D2) = (uint16_t)(wctl[2] | wctl[3] << 8);
	}
	for (int n = 0; n < 4; n++) PV[n].lchg = 0;
	/* (docs/33: NBG1's special priority - by the dot, or by the character for a picture of PF2's group 2: satconv.c) */
	{ static uint16_t sf_set = 0x0009; if (pv_sfpr != sf_set) { sf_set = pv_sfpr; VDP2_REG(0x0EA) = pv_sfpr; } }
}
/* (the kept part of a picture: its names, then its registers - docs/33. docs/40: a whole screen of names, area 3's demo
   3,567, is not written in a blank; the registers first then - the scroll and the maps of the new picture from its
   first line, the names racing the raster down the screen - not the old scroll over new names until the list ends) */
static uint16_t frt(void);
static uint32_t dg_qt, dg_qn;                         /* (docs/46: the names' writes in the blank - ticks, names - for SCREEN DIAGS' N and Q) */
static void pv_write(void)
{
	int k = nl_cur ^ 1;
	uint16_t t = frt(); dg_qn += nl_n[k];
	if (nl_n[k] > 512) { vdp2_regs(); nl_flush(k); } else { nl_flush(k); vdp2_regs(); }
	dg_qt += (uint16_t)(frt() - t);
}
static void vdp2_rest(void)
{
	pv_on = 0;
	pal_for = pv_frame;                         /* (the picture on the screen from this blank) */
	pal_apply();
}
/* VDP1's list (docs/32). VDP1 takes its list when the frame buffers change, at the blank's end; the slave wrote the
   list in the blank, after the VDP2 registers, and on the console that write is not always over by then: a command
   read half old and half new (a letter of BEST PILOTS gone for a frame, V13; gaps in the laser, V12). So there are two
   lists: a picture's goes to the one VDP1 is not on, as soon as it is converted, and one word - the link of the local
   coordinates' command before them - names it, the upload's first write in the blank (vdp1_flip). On the screen a
   frame later, with the picture's VDP2 part (kept a blank: above). */
#ifndef SPR_LINE
#define SPR_LINE 176                                   /* (docs/49: the line from which the slave makes the sprites' list itself) */
#endif
#define VT_MAX 1600                                    /* (commands a list: 2,045 fit, the menu's go after them) */
static volatile uint8_t vt_cur;                 /* (the list VDP1 is given - the slave's word: it flips) */
/* (docs/49, the owner's choice of docs/48's second way) The sprites' list is made by the master, in its wait loop -
   the time it has left of a frame - or, when the master has not made it by late in the slave's frame, by the slave as
   before. One maker at a time (spr_lk); the list goes to the list VDP1 is not on and is ready (gm_spr_ready one past
   gm_spr_done) until the slave's upload names it in the blank (vdp1_flip: gm_spr_done = gm_spr_ready). A maker that
   is not the one before purges its cache first: the sprites' state (satconv's sprite cells, their half of the hash
   table, its statics) is read fresh. Each word below has one writer; the other CPU reads it past its cache. */
volatile uint32_t gm_spr_go;                    /* (the slave: its satconv is set up) */
volatile uint32_t gm_spr_ready, gm_spr_f, gm_spr_who, gm_spr_nc;   /* (the maker: lists made, the frame of the last, who, its commands) */
volatile uint32_t gm_spr_done;                  /* (the slave: lists named to VDP1) */
volatile uint32_t gm_spr_t, gm_spr_n;           /* (the master: ticks making lists, lists made) */
volatile uint32_t gm_spr_sn;                    /* (the slave: lists it made itself) */
static uint8_t spr_lk;
static int spr_trylock(void) { volatile uint8_t *l = (volatile uint8_t *)NC(&spr_lk); int got; __asm__ volatile ("tas.b\t@%1\n\tmovt\t%0" : "=r"(got) : "r"(l) : "t", "memory"); return got; }
static void spr_unlock(void) { *(volatile uint8_t *)NC(&spr_lk) = 0; }
#define NCW(v) (*(volatile uint32_t *)NC(&(v)))
volatile uint16_t *gm_vdp1_cur(void) { return (volatile uint16_t *)VDP1_VRAM + VT_AT(*(volatile uint8_t *)NC(&vt_cur)); }   /* (menu.c: its commands after that list's) */
int gm_spr_pending(void) { return NCW(gm_spr_ready) != NCW(gm_spr_done); }   /* (menu.c: a list not yet named) */
void gm_vdp1_first(void) { *(volatile uint8_t *)NC(&vt_cur) = 0; NCW(gm_spr_done) = NCW(gm_spr_ready); ((volatile uint16_t *)VDP1_VRAM)[33] = VT_LINK(0); }   /* (the stop report: the first list) */
/* ---- docs/45: SCREEN DIAGS (the options screen; on by default) - two lines over the picture's top left, the last
   second's figures, so one recording of a played scene says where the time goes:
     P  pictures shown          G  the game's frames (the master)      L S U  the slave a picture: layers, sprites
     (with the VDP1 list), upload - thousands of cycles, a frame is 447   W  the slowest picture, all of it
     F  V33 instructions on MAME's core (code the translation lacks)
     X  the slave waiting for the master's next frame, C  the frame taken to the layers' start (the sprite copy),
     B  waiting for the blank, O  the sound, the colours, a kept VDP2 part - thousands of cycles a picture: with L S U
     they make up the whole second (447 x 60 / P a picture);  Z  uploads that ran past the blank;  N  names written a
     picture, Q  their writes and the VDP2 registers in the blank - thousands of cycles, part of U or O;  V  the most
     sprite commands in a list, K  blanks VDP1 was still drawing at - its list cut there (docs/46)
   Drawn as VDP1 sprites in RGB (SPCLMD: bit 15 set) from a font made at the start from the menu's, on a black box. */
#define DFONT_AT 0x71000                              /* (VDP1 VRAM: 46 characters of 8 x 8 RGB, 128 bytes each) */
static uint32_t dg_ot;                                /* (the slave's time in the sound, the colours, a kept VDP2 part since the last picture: ticks) */
static uint32_t dg_k, dg_v;                           /* (docs/46: SCREEN DIAGS' K - blanks VDP1 was still drawing at, its list then cut; V - most commands in a list) */
static volatile uint32_t dg_val[18];                  /* (P G L S U W F, then X C B O Z: made by the slave each second) */
static char dg_txt[2][48]; static uint8_t dg_len[2], dg_font;
static void dg_font_make(void)
{
	/* (from the menu's 4-bit font at 0x70000 - its pens 1: the glyph - yellow; 0 transparent) */
	for (int k = 0; k < 46; k++) {
		const volatile uint8_t *f = VDP1_VRAM + 0x70000 + k * 32; volatile uint16_t *d = (volatile uint16_t *)(VDP1_VRAM + DFONT_AT + k * 128);
		for (int i = 0; i < 32; i++) { uint8_t b = f[i]; d[2 * i] = (b >> 4) ? 0x83FFu : 0; d[2 * i + 1] = (b & 15) ? 0x83FFu : 0; }
	}
	dg_font = 1;
}
static int dg_idx(char c) { return c >= '0' && c <= '9' ? c - '0' + 1 : c >= 'A' && c <= 'Z' ? c - 'A' + 11 : 0; }
static char *dg_num(char *p, uint32_t v) { char t[10]; int n = 0; if (v > 99999) v = 99999; do { t[n++] = (char)('0' + v % 10); v /= 10; } while (v); while (n) *p++ = t[--n]; return p; }
static void dg_text(void)
{
	static const char nm[18] = { 'P', 'G', 'L', 'S', 'U', 'W', 'F', 'X', 'C', 'B', 'O', 'Z', 'N', 'Q', 'V', 'K', 0, 'M' };
	for (int l = 0; l < 2; l++) {
		char *p = dg_txt[l];
		for (int i = l ? 7 : 0, e = l ? 18 : 7; i < e; i++) { if (!nm[i]) continue; if (p != dg_txt[l]) *p++ = ' '; *p++ = nm[i]; p = dg_num(p, dg_val[i]); }
		dg_len[l] = (uint8_t)(p - dg_txt[l]);
	}
}
static int dg_cmds(volatile uint16_t *c)            /* (the box and the characters: commands written from c on; their count) */
{
	extern uint8_t gm_opt[8];
	if (!*(volatile uint8_t *)NC(&gm_opt[6])) return 0;
	if (!dg_font) dg_font_make();
	/* (docs/49: the text is the slave's, the list may be the master's - read past the cache) */
	const volatile uint8_t *ln = (const volatile uint8_t *)NC(dg_len); const volatile char (*tx)[48] = (const volatile char (*)[48])NC(dg_txt);
	int n = 0, w = 8 * (ln[0] > ln[1] ? ln[0] : ln[1]) + 4;
	c[0] = 0x0004; c[1] = 0; c[2] = 0x00C0; c[3] = 0x8000; c[4] = 0; c[5] = 0;
	c[6] = 0; c[7] = 0; c[8] = (uint16_t)w; c[9] = 0; c[10] = (uint16_t)w; c[11] = 19; c[12] = 0; c[13] = 19; c += 16; n++;
	for (int l = 0; l < 2; l++) for (int i = 0, e = ln[l] > 47 ? 47 : ln[l]; i < e; i++) {
		char ch = tx[l][i];
		if (ch == ' ') continue;
		c[0] = 0; c[1] = 0; c[2] = 0x00A8; c[3] = 0; c[4] = (uint16_t)((DFONT_AT + dg_idx(ch) * 128) >> 3); c[5] = 0x0108;
		c[6] = (uint16_t)(2 + 8 * i); c[7] = (uint16_t)(1 + 9 * l); c += 16; n++;
	}
	return n;
}
static void vdp1_list(void)
{
	struct sc_out *o = &SC;
	/* (a slot that held a sprite command keeps its constant words - link, mode, size: not written again unless the menu
	   or the stop report drew over the list, gm_vdp1_dirty; docs/24) */
	static int cmax[2];
	if (*(volatile int *)NC(&gm_vdp1_dirty)) cmax[0] = cmax[1] = 0;   /* (the master's word: past the cache) */
	int t = *(volatile uint8_t *)NC(&vt_cur) ^ 1, n = o->ncmd > VT_MAX ? VT_MAX : o->ncmd;
	NCW(gm_spr_nc) = (uint32_t)n;
	volatile uint16_t *c = (volatile uint16_t *)VDP1_VRAM + VT_AT(t);
	const struct sc_cmd *k0 = o->cmds + (o->ncmd - n);   /* (more than a list holds: the M92's first sprites - drawn last, in front - kept) */
	for (int i = 0; i < n; i++, c += 16) {
		const struct sc_cmd *k = &k0[i];
		/* (docs/48: words 0-1 and 6-7 as longs - four writes a command into VDP1 VRAM, was five; word 1, the link, is 0) */
		*(volatile uint32_t *)c = (uint32_t)((k->flip & 1 ? 0x10 : 0) | (k->flip & 2 ? 0x20 : 0)) << 16;
		if (i >= cmax[t]) { c[2] = 0x0080; c[5] = 0x0210; }
		c[3] = k->colr; c[4] = (uint16_t)((SCELL + k->cell * 128) >> 3);
		*(volatile uint32_t *)(c + 6) = (uint32_t)(uint16_t)k->x << 16 | (uint16_t)k->y;
	}
	if (n > cmax[t]) cmax[t] = n;
	{ int k = dg_cmds(c); if (k) { c += 16 * k; if (cmax[t] > n) cmax[t] = n; } }   /* (docs/45: the slots after n no longer hold a sprite's words) */
	c[0] = 0x8000;
}
static inline void vdp1_flip(void)
{
	if (!(VDP1_REG(0x10) & 2)) dg_k++;             /* (EDSR's CEF: the list being drawn has not reached its end) */
	uint32_t r = NCW(gm_spr_ready);
	if (r == NCW(gm_spr_done)) return;
	int t = vt_cur ^ 1;
	((volatile uint16_t *)VDP1_VRAM)[33] = VT_LINK(t);
	vt_cur = (uint8_t)t; NCW(gm_spr_done) = r;
	{ uint32_t n = NCW(gm_spr_nc); if (n > dg_v) dg_v = n; }
}
static void upload(void)
{
#ifdef SPRPROF
	up_t[0] = frt();
#endif
	struct sc_out *o = &SC;
	int dirty = *(volatile int *)NC(&gm_vdp1_dirty);                  /* (the menu or the stop report was over the picture: the colours sent too) */
	vdp1_flip();                                /* (first: before the blank's end, whatever else is late) */
	if (pv_on) { pv_write(); }   /* (the picture before's names and registers, if the slave did not write them while it waited) */
	/* NBG2's scroll, and its second part's from the first line where it differs (the master's interrupts: above) */
	{
		const struct sc_layer *ly = &o->nbg[2];
		if (ly->lchg && !ly->lfill) {          /* (docs/44: from the raster parts - in line order, none over another) */
		uint16_t x0 = 0, y0 = 0, m0 = 0; int split = 0; uint16_t x1 = 0, y1 = 0, m1 = 0;
		if (ly->lnp > 0) {
			const int16_t *q = ly->lpart[0];
			x0 = (uint16_t)(q[3] & 511); y0 = (uint16_t)((q[4] - q[0]) & 511); m0 = MP4(MAP_INDEX(2, q[2]));
			for (int i = 1; i < ly->lnp && i < 8; i++) {
				const int16_t *r = ly->lpart[i];
				uint16_t x = (uint16_t)(r[3] & 511), y = (uint16_t)((r[4] - r[0]) & 511), mp = MP4(MAP_INDEX(2, r[2]));
				if (x != x0 || y != y0 || mp != m0) { x1 = x; y1 = (uint16_t)(r[4] & 511); m1 = mp; split = r[0]; break; }
			}
		}
		*(volatile uint16_t *)NC(&nbg2_x[0]) = x0; *(volatile uint16_t *)NC(&nbg2_y[0]) = y0; *(volatile uint16_t *)NC(&nbg2_mp[0]) = m0;
		*(volatile uint16_t *)NC(&nbg2_x[1]) = x1; *(volatile uint16_t *)NC(&nbg2_y[1]) = y1; *(volatile uint16_t *)NC(&nbg2_mp[1]) = m1;
		*(volatile int *)NC(&nbg2_split) = split;
		} else if (ly->lchg) {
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
	}
	gm_vdp1_dirty = 0;
#ifdef SPRPROF
	up_t[1] = frt();
#endif
	if (pv_on) vdp2_rest();
#ifdef SPRPROF
	up_t[2] = frt();
#endif
	/* this picture's VDP2 part, kept for the next blank; its line scroll tables written now, to the tables not shown
	   (a layer's lines as at the last picture - satconv's lchg, its raster parts the same: nothing to do; docs/28) */
	for (int n = 0; n < 4; n++) {
		const struct sc_layer *ly = &o->nbg[n];
		PV[n].lchg = ly->lchg;
		if (!ly->lchg) continue;
		PV[n].non = (int16_t)ly->non; PV[n].np = (uint8_t)(ly->lnp > 8 ? 8 : ly->lnp);
		for (int i = 0; i < PV[n].np; i++) for (int j = 0; j < 5; j++) PV[n].part[i][j] = ly->lpart[i][j];
		if (n < 2) {
			lt_show[n] ^= 1; PV[n].flip = 1;
			volatile uint32_t *lt = (volatile uint32_t *)(VDP2_VRAM + (n ? LST1 : LST0) + 0x800u * lt_show[n]);
			if (ly->lfill)
				for (int k = 0; k < SC_LINES; k++) { lt[2 * k] = (uint32_t)(ly->line[k].x & 1023) << 16; lt[2 * k + 1] = (uint32_t)((ly->line[k].y + 512 * ly->line[k].map) & 1023) << 16; }
			else for (int i = 0; i < ly->lnp && i < 8; i++) {   /* (docs/44: from the raster parts; a line in none is hidden - its words as they were) */
				const int16_t *q = ly->lpart[i];
				uint32_t xw = (uint32_t)(q[3] & 1023) << 16, y = (uint32_t)(q[4] & 511), mo = 512u * (uint32_t)q[2];
				volatile uint32_t *w = lt + 2 * q[0];
				for (int k = q[0]; k <= q[1]; k++, w += 2) { w[0] = xw; w[1] = ((y + mo) & 1023) << 16; y = (y + 1) & 511; }
			}
		}
	}
#ifdef UPCHECK                                  /* (a test: the tables not written read back and compared - gm_sprprof[15]) */
	for (int n = 0; n < 2; n++) if (!o->nbg[n].lchg && o->nbg[n].lfill) {   /* (docs/44: a layer of parts only - not checked) */
		const struct sc_layer *ly = &o->nbg[n]; volatile uint32_t *lt = (volatile uint32_t *)(VDP2_VRAM + (n ? LST1 : LST0) + 0x800u * lt_show[n]);
		for (int k = 0; k < SC_LINES; k++) if (lt[2 * k] != (uint32_t)(ly->line[k].x & 1023) << 16 || lt[2 * k + 1] != (uint32_t)((ly->line[k].y + 512 * ly->line[k].map) & 1023) << 16) gm_sprprof[15]++;
	}
#endif
#ifdef SPRPROF
	up_t[3] = frt();
#endif
	pv_sfpr = SC.nbg[1].special == 1 ? 0x0005 : 0x0009;
	if (dirty) pal_dirty = 1;                   /* (the menu or the stop report wrote its colours: ours again) */
	if (*(volatile uint8_t *)NC(&ps_stop)) { *(volatile uint8_t *)NC(&ps_stop) = 0; pal_dirty = 1; }   /* (docs/36: a picture after a report - the game goes on: the colours are the game's again) */
	pv_on = 1; pv_frame = up_frame; pv_vbl = *(volatile uint32_t *)NC(&gm_vbl);
	if (nl_big) { vdp2_regs(); vdp2_rest(); }   /* (its names are in already: its registers and colours now) */
	nl_cur ^= 1; nl_big = 0;                    /* (this picture's names wait in their list; the other list is the next picture's) */
}
/* (the slave's own free-running timer, the clock / 128) */
static uint16_t frt(void) { uint8_t h = *(volatile uint8_t *)0xfffffe12; return (uint16_t)(h << 8 | *(volatile uint8_t *)0xfffffe13); }
uint32_t sc_prof_clock(void) { return frt(); }
extern uint32_t sc_prof[8];
/* ---- the memory's sums (docs/31): the program in RAM-H, the V33's ROM in RAM-L, COLD.BIN and G.BIN in the cart - a sum
   for each 64 KB as loaded (against SUMS.BIN, the build's own: sums.py), and again for the stop report and the menu's
   CREDITS page. None of it is ever written: a sum that changed is memory that changed. */
extern const uint8_t _etext[];
static uint32_t mrg_a[4], mrg_n[4];             /* (each region: its start, its bytes) */
static uint32_t gm_msum[100];
static uint32_t msum_blk(const uint32_t *p, uint32_t words) { uint32_t s = 0; for (; words; words--) s += *p++; return s; }
/* set: the sums kept; else compared - the blocks that differ << 16 | the first one's address >> 16 (0: none) */
uint32_t gm_mem_check(int set)
{
	int k = 0; uint32_t bad = 0, first = 0;
	for (int r = 0; r < 4; r++) for (uint32_t o = 0; o < mrg_n[r] && k < 100; o += 0x10000, k++) {
		uint32_t n = mrg_n[r] - o; if (n > 0x10000) n = 0x10000;
		uint32_t sum = msum_blk((const uint32_t *)(mrg_a[r] + o), n >> 2);
		if (set) gm_msum[k] = sum; else if (gm_msum[k] != sum) { if (!bad) first = (mrg_a[r] + o) >> 16; bad++; }
	}
	return bad << 16 | first;
}
/* The cart by 4 KB (docs/33): each block's sum and xor of its longs as loaded, kept in the V33's memory (GM_FSUM); a
   check gives the blocks that changed with the two differences - from them and the build's own files the long that
   changed and its new value can be worked out (tools/game/fsum.py), if it was one long. */
static uint32_t fs_n;
static void fs_blk(const uint32_t *p, uint32_t words, uint32_t *s, uint32_t *x) { uint32_t a = 0, b = 0; for (; words; words--) { uint32_t v = *p++; a += v; b ^= v; } *s = a; *x = b; }
void gm_fine_set(void)
{
	volatile uint32_t *f = (volatile uint32_t *)NC(GM_FSUM); uint32_t k = 0;
	for (int r = 2; r < 4; r++) for (uint32_t o = 0; o < mrg_n[r] && k < 1024; o += 0x1000, k++) {
		uint32_t n = mrg_n[r] - o; if (n > 0x1000) n = 0x1000;
		uint32_t a, b; fs_blk((const uint32_t *)(mrg_a[r] + o), n >> 2, &a, &b); f[2 * k] = a; f[2 * k + 1] = b;
	}
	*(volatile uint32_t *)NC(&fs_n) = k;
}
/* the blocks that changed (their count); the first max of them to ev: address, sum now - sum loaded, xor of the two xors */
int gm_fine_check(uint32_t *ev, int max)
{
	volatile uint32_t *f = (volatile uint32_t *)NC(GM_FSUM); uint32_t k = 0, kn = *(volatile uint32_t *)NC(&fs_n); int bad = 0;
	for (int r = 2; r < 4; r++) for (uint32_t o = 0; o < *(volatile uint32_t *)NC(&mrg_n[r]) && k < kn; o += 0x1000, k++) {
		uint32_t base = *(volatile uint32_t *)NC(&mrg_a[r]), n = *(volatile uint32_t *)NC(&mrg_n[r]) - o; if (n > 0x1000) n = 0x1000;
		uint32_t a, b; fs_blk((const uint32_t *)(base + o), n >> 2, &a, &b);
		if (a != f[2 * k] || b != f[2 * k + 1]) { if (bad < max) { ev[3 * bad] = base + o; ev[3 * bad + 1] = a - f[2 * k]; ev[3 * bad + 2] = b ^ f[2 * k + 1]; } bad++; }
	}
	return bad;
}
/* ---- the stop report (docs/22): the values of menu.c's gm_report */
volatile uint32_t gm_where_s;                 /* the slave: 1 waiting for a frame, 2 converting, 3 waiting for the blank, 4 the upload, 5 the sound */
void gm_report(int who, const uint32_t *v, int n, const uint32_t *r, int nr);
void gm_report2(int bad, const uint32_t *ev, int n);
static uint16_t frt(void);
static uint32_t code_at(uint32_t pc)            /* (two words of code, read past the cache; 0: not memory a program is in) */
{
	pc &= 0x0ffffffeu;
	if (!((pc >= 0x06000000u && pc < 0x06100000u) || (pc >= 0x02400000u && pc < 0x02800000u) || (pc >= 0x00200000u && pc < 0x00300000u))) return 0;
	return (uint32_t)*(volatile uint16_t *)NC(pc) << 16 | *(volatile uint16_t *)NC(pc + 2);
}
/* (docs/32) No blank for a quarter of a second: the SCU's mask written again with the game's four interrupts open, by the
   slave - once a stand; the mask's copy and the SCU's pending interrupts as found are kept for the report. If the
   blanks come back, the game goes on (REV on the CREDITS page counts it); if not, the report at 3 s. */
volatile uint32_t gm_revive, gm_rev_ims, gm_rev_ist;
static void revive(void)
{
	static uint32_t at = 0xffffffffu; uint32_t vb = *(volatile uint32_t *)NC(&gm_vbl);
	if (vb == at) return;
	at = vb;
	uint32_t ims = *(volatile uint32_t *)NC(0x06000348u), ist = *(volatile uint32_t *)0x25FE00A4;
	if (!*(volatile uint32_t *)NC(&gm_revive)) { *(volatile uint32_t *)NC(&gm_rev_ims) = ims; *(volatile uint32_t *)NC(&gm_rev_ist) = ist; }
	*(volatile uint32_t *)NC(&gm_revive) = *(volatile uint32_t *)NC(&gm_revive) + 1;
	*(volatile uint32_t *)0x25FE00A0 = ims & ~GM_INTS;
}
/* who: 0 the master stands, 1 the slave. why: 1 the slave - no frame for 3 s, the blanks going on; 2 the slave - no
   blank for 3 s; 3 the slave - no blank for 3 s while a picture waits for one; 4 the master's blank - no picture for
   3 s; 5 the master's blank - no frame for 5 s. */
static void report(int who, int why)
{
	extern uint32_t gm_v33_psip(void), gm_v33_sp(void), gm_v33_dbg(int); extern uint32_t gm_load_bad; extern volatile uint32_t gm_irq_held;
	static uint32_t memv; static uint8_t mem_done;
	uint32_t sp; __asm__ volatile ("mov r15,%0" : "=r"(sp));
	int on_slave = sp < 0x06004000u;
	volatile uint32_t *em = (volatile uint32_t *)NC(gm_exc[0]), *es = (volatile uint32_t *)NC(gm_exc[1]);
	/* (the slave's, the master's blanks standing and no exception of its: where is it? An NMI - above) */
	if (on_slave && (why == 2 || why == 3) && !em[0]) {
		*(volatile uint32_t *)NC(&gm_nmi_probe) = 1;
		volatile uint8_t *sf = (volatile uint8_t *)0x20100063, *com = (volatile uint8_t *)0x2010001F;
		uint32_t t; uint16_t tl;
		for (t = 0; (*sf & 1) && t < 200000; t++) { }
		*sf = 1; *com = 0x18;                                                                   /* (NMIREQ) */
		for (t = 0, tl = frt(); t < 4500 && !em[0]; ) { uint16_t n = frt(); t += (uint16_t)(n - tl); tl = n; }   /* (20 ms) */
	}
	uint32_t low = GM_STACK_LOW; while (low < 0x060FFC00u && *(volatile uint32_t *)NC(low) == 0x5AA55AA5u) low += 4;   /* (the master's stack: the lowest word used, jo_main's pattern above it) */
	uint32_t lows = 0x06002000u; while (lows < 0x06004000u && *(volatile uint32_t *)NC(lows) == 0x5AA55AA5u) lows += 4;   /* (the slave's) */
	volatile uint32_t *e = em[0] ? em : es;
	uint32_t r[22]; for (int i = 0; i < 15; i++) r[i] = e[5 + i];
	r[15] = gm_v33_dbg(0); r[16] = gm_v33_dbg(1);
	r[17] = *(volatile uint32_t *)0x25FE00A4;                              /* (the SCU's interrupts waiting) */
	r[18] = *(volatile uint32_t *)NC(0x06000348u);                         /* (the Boot ROM's copy of its mask) */
	r[19] = (uint32_t)why << 16 | (uint32_t)on_slave;
	r[20] = *(volatile uint32_t *)NC(&gm_irq_held);
	r[21] = *(volatile uint32_t *)NC(&gm_revive) << 24 | (*(volatile uint32_t *)NC(&gm_rev_ims) & 0xfff) << 12 | (*(volatile uint32_t *)NC(&gm_rev_ist) & 0xfff);
	uint32_t v[22] = { gm_v33_psip(), *(volatile uint32_t *)NC(&gm_where_m) << 16 | (*(volatile uint32_t *)NC(&gm_where_s) & 0xffff),
	                   *(volatile uint32_t *)NC(&gm_frame_no), *(volatile uint32_t *)NC(&gm_stat[1]), *(volatile uint32_t *)NC(&gm_vbl),
	                   *(volatile uint32_t *)NC(&gm_fallbacks), *(volatile uint32_t *)NC(&gm_fb_from), gm_v33_sp(),
	                   *(volatile uint32_t *)NC(&gm_mpc[0]), *(volatile uint32_t *)NC(&gm_mpc[1]), *(volatile uint32_t *)NC(&gm_mpr),
	                   memv, *(volatile uint32_t *)NC(&SC.rderr) << 16 | (*(volatile uint32_t *)NC(&SC.wrerr) & 0xffff),
	                   (gm_load_bad >> 16) << 16 | (uint32_t)SC.vbad,       /* (blocks not as the build's sums at the load; VRAM rows the write counts missed) */
	                   (low & 0xffff) << 16 | (lows & 0xffff),
	                   em[0] << 16 | (es[0] & 0xffff), e[1], e[3], e[2], e[4],
	                   e[0] ? code_at(e[1] - 4) : 0, e[0] ? code_at(e[1]) : 0 };
	*(volatile uint8_t *)NC(&ps_stop) = 1;     /* (the picture's colours not written over the report's) */
	/* (docs/33: every second time, the report's other page - the cart's changed 4 KB blocks) */
	static uint32_t fev[3 * 14]; static int fbad = -1; static uint8_t pg;
	if (fbad > 0 && (++pg & 1)) { gm_report2(fbad, fev, fbad < 14 ? fbad : 14); return; }
	gm_report(who, v, 22, r, 22);
	/* (the memory's sums take seconds: made once, and by the slave only - in the master's blank they stopped the
	   blank count, which read as the master's interrupts dead in V13's report. Bit 31: made) */
	if (!mem_done && on_slave) { memv = gm_mem_check(0) | 0x80000000u; mem_done = 1; v[11] = memv; gm_report(who, v, 22, r, 22); }
	if (fbad < 0 && on_slave) fbad = gm_fine_check(fev, 14);
}
uint32_t gm_cell_errs(void) { return *(volatile uint32_t *)NC(&SC.rderr) << 16 | (*(volatile uint32_t *)NC(&SC.rdbad) & 0xffff); }   /* (docs/39: reads made again, cells made from a source not its sum's) */   /* (the menu's CREDITS page) */
#define SWHERE(w) (*(volatile uint32_t *)NC(&gm_where_s) = (w))
static int gm_g3_len, gm_g4_len;                 /* (G4.BIN: the cells' sums, after G3.BIN's bytes in VDP2 VRAM - docs/39) */
volatile uint32_t gm_pavg[3];
#ifdef SC_LPROF
volatile uint32_t gm_lprof[62] __attribute__((used));
volatile uint32_t gm_larea[24] __attribute__((used)), gm_ltl[320] __attribute__((used)); volatile uint8_t gm_ltl_ar[160] __attribute__((used));
#endif
volatile uint32_t gm_conv_hist[18];             /* (docs/37: the pictures by their conversion's time, in steps of 32,768 cycles - [15] the longer ones; [16] frames the slave took no picture of; [17] the longest, in cycles) */
#ifdef SLOWLOG
volatile uint32_t gm_slow_log[12 * 160] __attribute__((used)), gm_slow_n __attribute__((used));
#endif
volatile uint32_t gm_cell_stat[6];              /* (docs/37: pictures with no cell for a tile, for a sprite; rows of unseen names let go; the most new tile cells in a picture) */
void gm_abus_lock(void); void gm_abus_unlock(void);
/* (docs/40: satconv's hash table is cells only, 16,384 x 2 bytes where its keys were - GM_HT_KEY, the low work RAM;
   the 16 KB its cells had here hold the tiles' index, 12 KB: in VDP1 VRAM since docs/37, read a byte at a time past
   the cache - six reads on the B-bus for each new tile) */
static uint32_t tidx_h[(8192 + 4096) / 4];
/* The sprite list (docs/33). The slave read it from the V33's sprite RAM as it converted - 2 to 6 ms after the
   vblank - while the master, a frame ahead, was already building the next list into the same RAM: a sprite read
   in neither state was gone for that picture (V14's capture: letters of BEST PILOTS in half its frames, where the
   game's frame is short and the builder starts early). The M92 draws from a copy made at the vblank. So: a copy
   here, at once, unless the builder is at work (bit 7 of the byte at E0051, set by the main loop around it:
   3000:075D-0781) before or after the copy - then the last good copy stands, as the board's would.
   nc: 0x20000000 to read the V33's memory past the cache (gm_yield: the cache is purged only as a picture starts). */
/* (docs/44: only the entries with a row on the screen, the test satconv's list makes - the game parks the unused ones
   above or below it; up to V23 all 2 KB were copied each picture. An entry keeps its words: 4 for each column) */
static int spr_copy(uint16_t *d, const volatile uint16_t *sp, int n)
{
	int got = 0;
	for (int offs = 0; offs < n;) {
		uint16_t w = sp[offs]; int len = 4 << ((w >> 11) & 3), y0 = 384 - 16 - (w & 0x1ff) - 8, nrow = 1 << ((w >> 9) & 3);
		if (offs + len > n) len = n - offs;
		if (!(y0 <= -16 || y0 - 16 * (nrow - 1) >= SC_LINES)) { for (int i = 0; i < len; i++) d[got + i] = sp[offs + i]; got += len; }
		offs += len;
	}
	return got;
}
static void take_sprites(const volatile struct gm_frame *fr, uint32_t nc)
{
	extern uint8_t v33_e[]; static uint16_t sb[2][0x400]; static uint8_t sbi; static int sb_list = 0x400;
	const volatile uint8_t *busy = (const volatile uint8_t *)NC(&v33_e[0x51 ^ 1]);
	const uint16_t *sctl = (const uint16_t *)(V33MEM + 0xf9000);
	uint32_t spr = fr->spr;
	if (spr & 1) {          /* (the master's copy, made as the frame ended: the slave was at the picture before - glue.c publish) */
		int got = (int)(spr >> 16);             /* (docs/44: the master copied only the entries on the screen - glue.c commit) */
		const volatile uint32_t *sp = (const volatile uint32_t *)((GM_SSNAP + 0x800u * (spr >> 1 & 1)) | nc); uint32_t *d = (uint32_t *)sb[sbi ^ 1];
		for (int i = 0; i < got / 2; i++) d[i] = sp[i];
		sbi ^= 1; sb_list = got;
	} else if (!(*busy & 0x80)) {
		int n = (sctl[2] & 0xff) == 8 ? ((0x100 - sctl[0]) & 0xff) * 4 : 0x400;
		int got = spr_copy(sb[sbi ^ 1], (const volatile uint16_t *)((uint32_t)(V33MEMC + 0xf8000) | nc), n);
		if (!(*busy & 0x80)) { sbi ^= 1; sb_list = got; } else gm_spr_kept++;
	} else gm_spr_kept++;
	IN.sbuf = sb[sbi]; IN.sprite_list = sb_list;
#ifdef GM_SPR_LAG                                /* (a test, docs/37: the picture's sprites those of the frame before) */
	{ static int pl = 0x400, cl = 0x400; static uint8_t pi; if (pi != sbi) { pl = cl; cl = sb_list; pi = sbi; } IN.sbuf = sb[sbi ^ 1]; IN.sprite_list = pl; }
#endif
}
/* Sprite pictures while the layers are made (docs/40). Where the game changes a whole screen's names at once - area
   3's demo 423 frames in: PF1 and PF2 change maps, 3,567 names and 415 tiles - the layers' part of a picture takes the
   slave five frames in the console model and 8-12 on the console, and all that time the screen stood: the picture
   before, sprites and all. satconv calls here before each name it makes again (SC_YIELD). At a blank's start - the
   master's count of blanks moved:
   - the sprite list made in the blank before goes to VDP1 (one word), the kept VDP2 part of the picture before is
     written (it waited for the pass's end), the colours, the sound board's commands;
   - the pass a frame and a half old - or most of a frame, and still at NBG0 or NBG1: it will not end in this frame -
     the newest frame's sprites are converted and listed for the next blank.
   So the sprites move every frame over the layers of the picture before, and the layers follow whole when their pass
   ends. A pass with one blank in it (a late picture, 30 a second) is as it was: sprites a frame ahead of their layers
   at every second picture would shake against the ground. */
#ifndef GM_YIELD_T
#define GM_YIELD_T 12300u                       /* (the slave's timer: 3,515 a frame) */
#endif
/* (docs/49) The sprites' list of frame f from in's sprites, by either CPU (who: 1 the master, 2 the slave): 0 if the
   other one is at it, a list waits to be named, or f's list is made already */
static int spr_make(struct sc_in *in, uint32_t f, uint32_t who)
{
	if (!spr_trylock()) return 0;
	if (gm_spr_pending() || NCW(gm_spr_f) == f) { spr_unlock(); return 0; }
	if (NCW(gm_spr_who) != who) gm_purge();     /* (the other CPU made the last: its writes are in memory, not in this cache) */
	sc_sprites(&SC, in, 1);
	vdp1_list();
	NCW(gm_spr_who) = who; NCW(gm_spr_f) = f;
	NCW(gm_spr_ready) = NCW(gm_spr_ready) + 1;   /* (last: the list whole) */
	spr_unlock();
	return 1;
}
/* the master, in its wait loop (glue.c v33_idle): the newest frame's list, from the copy of the sprite RAM commit made */
static struct sc_in INM;
int gm_spr_master(void)
{
	static int init;
	if (!init) {
		if (!NCW(gm_spr_go)) return 0;
		gm_purge(); INM = IN; init = 1;           /* (the slave's set-up, read fresh) */
	}
	static uint32_t f_had;                        /* (the frame whose list is made: nothing more to look at until the next) */
	uint32_t f = gm_frame_no;                     /* (the master's own word) */
	if (!f || f == f_had) return 0;
	if (NCW(gm_spr_f) == f) { f_had = f; return 0; }
	if (gm_spr_pending()) return 0;
	if (*(volatile uint32_t *)NC(&gm_where_m) >= 7) return 0;   /* (the menu, a disc read) */
	uint32_t spr = ((const volatile struct gm_frame *)NC(&gm_frames[f & 1]))->spr;
	if (!(spr & 1)) return 0;
	uint16_t t0 = frt();
	const uint16_t *sb = (const uint16_t *)(GM_SSNAP + 0x800u * (spr >> 1 & 1));
	int got = (int)(spr >> 16);
	SC_ROW_FRESH(sb, 2 * got + 16);               /* (the copy was written past this cache: its lines read fresh) */
	INM.sbuf = sb; INM.sprite_list = got;
	if (!spr_make(&INM, f, 1)) return 0;
	f_had = f;
	NCW(gm_spr_t) = NCW(gm_spr_t) + (uint16_t)(frt() - t0); NCW(gm_spr_n) = NCW(gm_spr_n) + 1;
	return 1;
}
static uint32_t y_vbl, y_f, y_blanks, y_made, y_t; static uint16_t y_last; static uint8_t y_own, y_want;
volatile uint32_t gm_ysp[4];                    /* (sprite pictures made in a pass, shown; blanks found too late; passes with any) */
void gm_snd_service(void);
void gm_yield(int nbg)
{
	uint32_t vb = *(volatile uint32_t *)NC(&gm_vbl);
	if (vb != y_vbl) {
		y_vbl = vb; y_blanks++; y_want = 0;
		if (*(volatile uint32_t *)NC(&gm_where_m) >= 7) return;          /* (the menu, a disc read: the picture stands) */
		if (VDP2_TVSTAT & 8) {
			if (y_made && gm_spr_pending()) { vdp1_flip(); gm_ysp[1]++; }
			if (pv_on && vb != pv_vbl) { pv_write(); vdp2_rest(); }
			else pal_apply();
		} else gm_ysp[2]++;
		gm_snd_service();
		/* (the pass's own time: over a frame and a half, or most of a frame with the first two layers not done. A pass
		   that began late in a frame - the game late with its frame - sees a blank early: not a long pass) */
		{ uint16_t t = frt(); y_t += (uint16_t)(t - y_last); y_last = t; }
		/* (docs/41: V21 asked at a frame and a half, or most of a frame at NBG0 / NBG1. On the console area 2's demo
		   makes a picture in about two frames all through: its sprites - the stone blocks - went a frame ahead of
		   their layers at every second picture and shook against the ground. Only a pass over three and a half
		   frames old now: a whole screen's names, not a slow scene) */
		(void)nbg;
		y_want = y_t > GM_YIELD_T;
	}
	if (!y_want) return;
	/* (docs/49: the sprites of the newest frame - the master's list if it has made one (named at the next blank, above),
	   else made here as before when the master has not got to it) */
	uint32_t f = *(volatile uint32_t *)NC(&gm_frame_no);
	if (f == y_f) return;
	y_want = 0; y_f = f;
	if (!gm_spr_pending() && NCW(gm_spr_f) != f) {
		take_sprites((const volatile struct gm_frame *)NC(&gm_frames[f & 1]), 0x20000000u);
		if (!spr_make(&IN, f, 2)) return;
	}
	if (!y_made++) gm_ysp[3]++;
	gm_ysp[0]++;
}
static void slave_main(void)
{
	*(volatile uint8_t *)0xfffffe16 = (uint8_t)((*(volatile uint8_t *)0xfffffe16 & ~3) | 2);
	{ uint32_t sp; __asm__ volatile ("mov r15,%0" : "=r"(sp)); *(volatile uint32_t *)NC(&gm_stat[14]) = sp; }   /* (which CPU: its stack) */
	/* (docs/32: the slave's exceptions to its own table; its stack - 0x06004000 down, the boot's IP.BIN under it from
	   0x06002000, the Boot ROM's tables under that: a pattern, the stop report shows the lowest word used) */
	__jo_core_set_interrupt_handler(4, gm_exc_s4); __jo_core_set_interrupt_handler(6, gm_exc_s6);
	__jo_core_set_interrupt_handler(9, gm_exc_s9); __jo_core_set_interrupt_handler(10, gm_exc_s10);
	{ uint32_t sp; __asm__ volatile ("mov r15,%0" : "=r"(sp)); for (uint32_t a = 0x06002000u; a + 256 < sp && a < 0x06004000u; a += 4) *(volatile uint32_t *)a = 0x5AA55AA5u; }
	const uint8_t *g = (const uint8_t *)GM_G_AT;
	uint32_t nt = *(const uint32_t *)(g + 4), ns = *(const uint32_t *)(g + 8);
	/* RTG2 (pack_game.py, docs/22): the tile codes' bitmap and ranks, the tiles, the packed sprites in the cart; the
	   sprite codes' bitmap, ranks, map and offsets in VDP2 VRAM (G2.BIN) */
	(void)ns;
	IN.tbm = g + 16; IN.trk = g + 16 + 8192; IN.tiles = g + 16 + 8192 + 4096; IN.sprs = IN.tiles + nt * 32;
	/* (docs/37, docs/40) The tiles' index - the codes' bitmap and ranks, 12 KB - out of the cart, to RAM-H. A tile's
	   place in the pack is its rank; a read of the index that is not right gives another tile's graphics. Each long
	   read from the cart until two reads agree. */
	{ const volatile uint32_t *sn = (const volatile uint32_t *)NC(g + 16); volatile uint32_t *d = (volatile uint32_t *)NC(tidx_h);
	  for (int i = 0; i < (8192 + 4096) / 4; i++) {
		gm_abus_lock();
		uint32_t a = sn[i], b = sn[i];
		for (int t = 0; a != b && t < 8; t++) { a = b; b = sn[i]; }
		gm_abus_unlock();
		d[i] = a;
	  }
	  IN.tbm = (const uint8_t *)tidx_h; IN.trk = IN.tbm + 8192; }
	{ const uint8_t *g2 = (const uint8_t *)GM_G2_VRAM; uint32_t nsc = 0;
	  for (int i = 0; i < 1024; i++) { uint32_t w = *(const volatile uint32_t *)(g2 + 4 * i); while (w) { w &= w - 1; nsc++; } }
	  IN.sbm = g2; IN.srk = g2 + 4096; IN.smap = g2 + 6144; IN.soff2 = g2 + ((6144 + 2 * nsc + 3) & ~3u); }
	if (gm_g3_len) { IN.sprs_over = (const uint8_t *)GM_G3_VRAM; IN.sprs_cut = (long)(GM_G_END - GM_G_AT) - (long)(IN.sprs - g); }
	if (gm_g4_len >= (int)((nt + 3) & ~3u) + (int)ns) { IN.tsum = (const uint8_t *)(GM_G3_VRAM + ((uint32_t)(gm_g3_len + 3) & ~3u)); IN.ssum = IN.tsum + ((nt + 3) & ~3u); }
#ifdef GM_VGEN
	{ extern volatile uint32_t gm_vgen[256], gm_vall; IN.vgen = (const volatile uint32_t *)NC(gm_vgen); IN.vall = (const volatile uint32_t *)NC(&gm_vall); { extern volatile uint8_t gm_vblk[2048]; IN.vblk = (const volatile uint8_t *)NC(gm_vblk); } }   /* (docs/27: read past the cache) */
#endif
	sc_tables((uint16_t *)GM_HT_KEY);               /* (the slave's alone, through its cache) */
	SC.tcell = (uint8_t *)VDP2_VRAM; SC.scell = (uint8_t *)(VDP1_VRAM + SCELL);
	for (int n = 0; n < 4; n++) for (int m = 0; m < SC_MAPS; m++) SC.nbg[n].name[m] = (uint32_t *)(VDP2_VRAM + MAP_INDEX(n, m) * 0x4000);
	/* (what each name was made from - names made again only where the M92's map changed: the slave's alone, through
	   its cache; its purge each frame is for the V33's VRAM, these are written through) */
	for (int n = 0; n < 4; n++) for (int m = 0; m < SC_MAPS; m++) SC.nbg[n].src[m] = (uint32_t *)GM_SRC(n, m);
	sc_init(&SC);
	gm_spr_go = 1;                                  /* (docs/49: the master may make the sprites' lists now - written through) */
	uint32_t done = 0, seen_f = 0, f_vbl = 0, last_v = 0, v_t = 0, rep_t = 0; uint16_t t_last = frt();
	for (;;) {
		QUIET();
		SWHERE(5);
		{ uint16_t to = frt(); gm_snd_service(); dg_ot += (uint16_t)(frt() - to); }   /* (the sound board's commands: snd.c) */
		SWHERE(1);
		uint32_t f = *(volatile uint32_t *)NC(&gm_frame_no);
		/* the master stood 3 s (no frame while the blanks go on, or no blank in 3 s of the slave's own clock): the report */
		{ uint16_t t = frt(); uint32_t vb = *(volatile uint32_t *)NC(&gm_vbl); v_t += (uint16_t)(t - t_last); t_last = t;
		  if (vb != last_v) { last_v = vb; v_t = 0; }
		  if (f != seen_f) { seen_f = f; f_vbl = vb; }
		  int menu = *(volatile uint32_t *)NC(&gm_where_m) >= 7;
		  if (menu) { f_vbl = vb; v_t = 0; }                    /* (docs/36: the game stands on purpose - not counted after) */
		  if (f > 600 && !menu && v_t > 55000u && v_t < 3u * 223000u) revive();
		  if (f > 600 && !menu && ((vb - f_vbl > 180) || v_t > 3u * 223000u) && (uint32_t)(vb - rep_t) > 60) { rep_t = vb; int nb = v_t > 3u * 223000u; if (nb) v_t = 0; report(0, nb ? 2 : 1); } }
		/* (the last picture's VDP2 part, when no new picture comes with the next blank: written here, in that blank - docs/31) */
		if (pv_on && *(volatile uint32_t *)NC(&gm_vbl) != pv_vbl && (VDP2_TVSTAT & 8)) { uint16_t to = frt(); SWHERE(4); pv_write(); vdp2_rest(); SWHERE(1); dg_ot += (uint16_t)(frt() - to); }
		/* (and the colours, each blank the slave is not at a picture: the frame after the one shown may have ended since) */
		{ static uint32_t pal_vbl; uint32_t vb = *(volatile uint32_t *)NC(&gm_vbl); if (vb != pal_vbl && (VDP2_TVSTAT & 8)) { uint16_t to = frt(); pal_vbl = vb; pal_apply(); dg_ot += (uint16_t)(frt() - to); } }
		if (f == done) continue;
		uint16_t tgot = frt();                                /* (docs/45: the frame taken - SCREEN DIAGS' X before it, C after) */
		if (done && f - done > 1) { volatile uint32_t *ch = (volatile uint32_t *)NC(gm_conv_hist); ch[16] += f - done - 1; }
		done = f; up_frame = f;
		if ((*(volatile uint32_t *)NC(&gm_test) & 2) && (f & 1)) { *(volatile uint32_t *)NC(&gm_stat[0]) = f; continue; }   /* (the test: every second frame) */
		const volatile struct gm_frame *fr = (const volatile struct gm_frame *)NC(&gm_frames[f & 1]);
		IN.nseg = fr->nseg > 8 ? 8 : fr->nseg;
		for (int i = 0; i < IN.nseg; i++) { IN.seg[i].y0 = fr->seg[i].y0; IN.seg[i].y1 = fr->seg[i].y1; for (int j = 0; j < 16; j++) IN.seg[i].ports[j] = fr->seg[i].ports[j]; }
#ifdef GM_PORT_LAG                               /* (a test, docs/37: the picture's ports those of the frame before) */
		{ static struct sc_seg ps[8]; static int pn; struct sc_seg cs[8]; int cn = IN.nseg;
		  for (int i = 0; i < cn; i++) cs[i] = IN.seg[i];
		  if (pn) { IN.nseg = pn; for (int i = 0; i < pn; i++) IN.seg[i] = ps[i]; }
		  for (int i = 0; i < cn; i++) ps[i] = cs[i];
		  pn = cn; }
#endif
		gm_purge();                                           /* (the slave's cache purged: the V33's memory read through it, fresh) */
		IN.vram = (const uint16_t *)(V33MEMC + 0xd0000); IN.pal = (const uint16_t *)(V33MEMC + 0xf8800);
		{ uint32_t rs = fr->rs;                               /* (the frame's rowscroll tables, the master's copies - through the cache just purged: docs/33) */
		  for (int L = 0; L < 2; L++) IN.rs[L] = rs >> L & 1 ? (const uint16_t *)(GM_RSNAP + 0x400u * (2 * L + (rs >> (4 + L) & 1))) : 0; }
		uint16_t tsp = frt();
		uint32_t vb_take = *(volatile uint32_t *)NC(&gm_vbl);   /* (docs/49: the sprites are the master's - see below) */
		uint16_t t0 = frt();
		SWHERE(2);
		y_vbl = *(volatile uint32_t *)NC(&gm_vbl); y_f = f; y_blanks = 0; y_made = 0; y_t = 0; y_last = t0; y_want = 0;
		sc_layers(&SC, &IN);
		/* (docs/49) The sprites: the master's list of this frame or a newer one, made in its wait loop. Not made yet -
		   the slave waits for it while there is time: it makes the list itself from line SPR_LINE on, in the blank or a
		   frame late (the master's own time taken - a busy scene, the menu), as up to V28. The master at it: waited for.
		   ts: the slave's own time making it (SCREEN DIAGS' S is the maker's, master or slave). */
		uint16_t ts_own = 0;
		{ uint32_t spins = 0;
		  for (;;) {
			if (gm_spr_pending() || NCW(gm_spr_f) - f < 0x80000000u) break;
			uint16_t st = VDP2_TVSTAT; unsigned ln = (VDP2_VCNT >> 1) & 0x1ffu;
			int late = *(volatile uint32_t *)NC(&gm_vbl) != vb_take || (st & 8) || ln >= SPR_LINE || ++spins > 400000u;
			if (!late) continue;
			uint32_t f2 = *(volatile uint32_t *)NC(&gm_frame_no);   /* (the newest frame's sprites, as gm_yield) */
			take_sprites((const volatile struct gm_frame *)NC(&gm_frames[f2 & 1]), 0x20000000u);
			uint16_t tm = frt();
			if (spr_make(&IN, f2, 2)) { ts_own = (uint16_t)(frt() - tm); NCW(gm_spr_sn) = NCW(gm_spr_sn) + 1; break; }
			if (spins > 400000u) break;       /* (the lock not let go: the picture without a new list) */
		  } }
		{ volatile uint32_t *cs = (volatile uint32_t *)NC(gm_cell_stat); cs[0] = SC.tmiss_pics; cs[1] = *(volatile int *)NC(&SC.smiss_pics); cs[2] = SC.tpurged; if ((uint32_t)SC.tnew > cs[3]) cs[3] = (uint32_t)SC.tnew; cs[4] = (uint32_t)SC.vbad; cs[5] = SC.rderr << 16 | (SC.rdbad & 0xffff); }
		uint16_t t1 = frt();
		SWHERE(3);
		uint32_t v = *(volatile uint32_t *)NC(&gm_vbl);
		{ uint32_t wt = 0; uint16_t tl = frt();                /* (the upload in the vblank; no blank in 3 s - the master's
		                                                          interrupts stand: the report from here, docs/27) */
		  while (*(volatile uint32_t *)NC(&gm_vbl) == v) {
			QUIET();
			uint16_t t = frt(); wt += (uint16_t)(t - tl); tl = t;
			if (wt > 55000u && wt < 3u * 223000u && *(volatile uint32_t *)NC(&gm_frame_no) > 600) revive();
			if (wt > 3u * 223000u && *(volatile uint32_t *)NC(&gm_frame_no) > 600) { wt = 0; report(0, 3); } } }
		uint16_t t2 = frt();
		SWHERE(4);
		upload();
		uint16_t t3 = frt();
		int dg_late = !(VDP2_TVSTAT & 8);                     /* (the upload ended outside the blank) */
#ifdef SPRPROF
		gm_sprprof[11] += (uint16_t)(up_t[1] - up_t[0]); gm_sprprof[12] += (uint16_t)(up_t[2] - up_t[1]); gm_sprprof[13] += (uint16_t)(up_t[3] - up_t[2]); gm_sprprof[14] += (uint16_t)(t3 - up_t[3]);
#endif
		/* (docs/43: the slave's time a picture on the console, by part - the layers, the sprites, the upload - a mean of
		   the last 64 pictures in thousands of cycles (a frame is 447): the CREDITS page's PIC line, opened in the scene) */
		{ /* (docs/45: the second's figures for SCREEN DIAGS) */
		  static uint32_t s_n, s_l, s_s, s_u, s_w, s_v, s_f0, s_g0, s_x, s_c, s_b, s_o, s_z; static uint16_t t3p;
		  uint32_t tl = (uint16_t)(sc_prof[4] - sc_prof[0]), ts = ts_own, tsw = (uint16_t)(t1 - sc_prof[4]) - ts_own, tu = (uint16_t)(t3 - t2), tw = (uint16_t)(t1 - tsp) + tu;
		  s_n++; s_l += tl; s_s += ts; s_u += tu; if (tw > s_w) s_w = tw;
		  /* (X: from the last upload's end to this frame taken, less O - waiting for the master's frame; C: the frame
		     taken to the layers' start - the purge, the ports, the sprite copy; B: waiting for the blank; O: the sound,
		     the colours, a kept VDP2 part between pictures; Z: uploads that ended outside the blank) */
		  { uint32_t x = (uint16_t)(tgot - t3p), o = dg_ot; dg_ot = 0; s_x += x > o ? x - o : 0; s_o += o; }
		  s_c += (uint16_t)(sc_prof[0] - tgot); s_b += (uint16_t)(t2 - t1) + tsw; s_z += (uint32_t)dg_late; t3p = t3;
		  uint32_t vb = *(volatile uint32_t *)NC(&gm_vbl);
		  if (vb - s_v >= 60) {
			uint32_t g = *(volatile uint32_t *)NC(&gm_frame_no), f = *(volatile uint32_t *)NC(&gm_fallbacks);
			dg_val[0] = s_n * 60 / (vb - s_v); dg_val[1] = (g - s_g0) * 60 / (vb - s_v);
			dg_val[2] = s_l * 128 / s_n / 1000; { static uint32_t mt0, mn0, sn0; uint32_t mt = NCW(gm_spr_t), mn = NCW(gm_spr_n), sn = NCW(gm_spr_sn), k = (mn - mn0) + (sn - sn0);
			  dg_val[3] = k ? (s_s + (mt - mt0)) * 128 / k / 1000 : 0;   /* (docs/49: S - a list's making, the master's or the slave's) */
			  dg_val[17] = sn - sn0; mt0 = mt; mn0 = mn; sn0 = sn; } dg_val[4] = s_u * 128 / s_n / 1000; dg_val[5] = s_w * 128 / 1000;
			dg_val[6] = f - s_f0;
			dg_val[7] = s_x * 128 / s_n / 1000; dg_val[8] = s_c * 128 / s_n / 1000; dg_val[9] = s_b * 128 / s_n / 1000; dg_val[10] = s_o * 128 / s_n / 1000; dg_val[11] = s_z; dg_val[12] = dg_qn / s_n; dg_val[13] = dg_qt * 128 / s_n / 1000; dg_qn = dg_qt = 0; dg_val[14] = dg_v; dg_val[15] = dg_k; dg_v = dg_k = 0;
			dg_text();
			s_v = vb; s_g0 = g; s_f0 = f; s_n = s_l = s_s = s_u = s_w = s_x = s_c = s_b = s_o = s_z = 0;
		  } }
		{ static uint32_t pa[3], pn; extern volatile uint32_t gm_pavg[3];
		  pa[0] += (uint16_t)(sc_prof[4] - sc_prof[0]); pa[1] += ts_own; pa[2] += (uint16_t)(t3 - t2);
		  if (++pn == 64) { volatile uint32_t *g = (volatile uint32_t *)NC(gm_pavg); for (int i = 0; i < 3; i++) { g[i] = pa[i] * 2 / 1000; pa[i] = 0; } pn = 0; } }   /* (ticks of 128 cycles, 64 pictures: x 128 / 64 / 1000) */
#ifdef SC_LPROF                                  /* (a test, docs/44: satconv's phases from LPROF_FROM on; pgrun.py) */
		{ extern uint32_t sc_lprof[4][4], sc_lprof2[4][4], sc_lprof3[4][4]; if (*(volatile uint32_t *)NC(&gm_vbl) < LPROF_FROM) for (int i = 0; i < 16; i++) (&sc_lprof[0][0])[i] = (&sc_lprof2[0][0])[i] = (&sc_lprof3[0][0])[i] = 0;
		  else { gm_lprof[0]++; gm_lprof[1] += (uint16_t)(t1 - t0); gm_lprof[2] += (uint16_t)(t3 - t2); gm_lprof[3] += (uint16_t)(sc_prof[4] - sc_prof[0]);
		         gm_lprof[36] += (uint16_t)(sc_prof[5] - sc_prof[4]); gm_lprof[37] += (uint16_t)(sc_prof[6] - sc_prof[5]); gm_lprof[38] += (uint16_t)(t1 - sc_prof[6]); gm_lprof[39] += (uint32_t)SC.ncmd * 128; gm_lprof[40] += (uint16_t)(t0 - tsp); gm_lprof[41] += ts_own ? 1 : 0;
#ifdef SC_DBGN
		         for (int i = 0; i < 4; i++) gm_lprof[58 + i] += SC.dbgt[i];
#endif
		       }
#if defined(SC_DBGN) && !defined(SLOWLOG)
		  for (int i = 0; i < 4; i++) SC.dbgt[i] = 0;
#endif
		  for (int i = 0; i < 16; i++) { gm_lprof[4 + i] = (&sc_lprof[0][0])[i]; gm_lprof[20 + i] = (&sc_lprof2[0][0])[i]; gm_lprof[42 + i] = (&sc_lprof3[0][0])[i]; } }
		{ /* (docs/45: the whole slave cycle a picture - the copy, the conversion, the upload's wait not counted - by the
		     game's area byte and by 600 blanks; pgrun.py) */
		  extern uint8_t v33_e[]; uint32_t tk = (uint16_t)(t1 - tsp) + (uint16_t)(t3 - t2);
		  uint32_t ar = *(volatile uint8_t *)NC(&v33_e[(0xE21D7 - 0xE0000u) ^ 1]) & 7, st = *(volatile uint8_t *)NC(&v33_e[(0xE229D - 0xE0000u) ^ 1]);
		  if (st == 1) { gm_larea[ar * 3]++; gm_larea[ar * 3 + 1] += tk; if (tk * 128 > 447000u) gm_larea[ar * 3 + 2]++; }
		  uint32_t b = *(volatile uint32_t *)NC(&gm_vbl) / 600; if (b < 160) { gm_ltl[2 * b]++; gm_ltl[2 * b + 1] += tk; gm_ltl_ar[b] = (uint8_t)(ar | (st == 1 ? 0x10 : 0)); } }
#endif
		for (int i = 0; i < 4; i++) gm_stat[2 + (i < 3 ? i : 2)] = 0;
		gm_stat[2] = (uint32_t)(uint16_t)(sc_prof[1] - sc_prof[0]) * 128; gm_stat[3] = (uint32_t)(uint16_t)(sc_prof[2] - sc_prof[1]) * 128;
		gm_stat[4] = (uint32_t)(uint16_t)(sc_prof[3] - sc_prof[2]) * 128; gm_stat[7] = (uint32_t)(uint16_t)(sc_prof[4] - sc_prof[3]) * 128;
		gm_stat[14] = (uint32_t)(uint16_t)(t1 - sc_prof[4]) * 128;
		{ volatile uint32_t *ch = (volatile uint32_t *)NC(gm_conv_hist); uint32_t ct = (uint16_t)(t1 - t0); ch[ct >> 8 < 15 ? ct >> 8 : 15]++; if (ct * 128 > ch[17]) ch[17] = ct * 128;
#ifdef SLOWLOG                                   /* (docs/39, a test build: the pictures over 400,000 cycles - the blank, the cycles, the new tile and sprite cells; pgrun.py) */
		  { extern volatile uint32_t gm_slow_log[12 * 160], gm_slow_n; if (ct * 128 > 400000 && gm_slow_n < 160) { volatile uint32_t *sl = (volatile uint32_t *)NC(&gm_slow_log[12 * gm_slow_n]); sl[0] = *(volatile uint32_t *)NC(&gm_vbl); sl[1] = ct * 128; sl[2] = (uint32_t)SC.tnew << 16 | ((uint32_t)SC.snew & 0xffff); sl[3] = SC.dbg[0] << 16 | (SC.dbg[1] & 0xffff); sl[4] = SC.dbg[2] << 16 | (SC.dbg[3] & 0xffff); sl[5] = SC.dbg[5]; for (int i = 0; i < 4; i++) sl[6 + i] = (uint32_t)(uint16_t)(sc_prof[i + 1] - sc_prof[i]) * 128; sl[10] = (uint32_t)(uint16_t)(t1 - sc_prof[4]) * 128; sl[11] = 0;
#if defined(SC_DBGT) || defined(SC_DBGN) || defined(SC_DBGB)
		    sl[6] = SC.dbgt[0] * 128; sl[7] = SC.dbgt[1] * 128; sl[8] = SC.dbgt[2] * 128; sl[9] = SC.dbgt[3] * 128;
#endif
		    gm_slow_n++; }
#if defined(SC_DBGT) || defined(SC_DBGN) || defined(SC_DBGB)
		  for (int i = 0; i < 4; i++) SC.dbgt[i] = 0;
#endif
		   for (int i = 0; i < 6; i++) SC.dbg[i] = 0; }
#endif
		}
		gm_stat[5] += (uint32_t)(uint16_t)(t1 - t0); gm_stat[15] += (uint32_t)(uint16_t)(t3 - t2);   /* (ticks of 128 cycles, run totals: convert, upload) */
		gm_stat[1]++; { extern volatile uint32_t gm_spare; gm_stat[6] = *(volatile uint32_t *)NC(&gm_spare); }   /* (the master's spare ticks: glue.c) */ gm_stat[13] = *(volatile uint32_t *)NC(&gm_save_stat);   /* (the save: save.c) */
#ifdef SPRPROF
		gm_sprprof[0] += (uint16_t)(sc_prof[5] - sc_prof[4]); gm_sprprof[1] += (uint16_t)(sc_prof[6] - sc_prof[5]); gm_sprprof[2] += (uint16_t)(t1 - sc_prof[6]); gm_sprprof[3]++; gm_sprprof[4] += (uint32_t)SC.ncmd; gm_sprprof[5] += (uint32_t)SC.snew; gm_sprprof[6] += (uint32_t)SC.tnew; gm_sprprof[7] += (uint16_t)(sc_prof[4] - sc_prof[0]); gm_sprprof[8] = (uint32_t)SC.vbad; if (SC.vbad && !gm_sprprof[9]) { gm_sprprof[9] = gm_sprprof[3]; gm_sprprof[10] = (uint32_t)SC.vbad_row; }
#endif
		*(volatile uint32_t *)NC(&gm_stat[0]) = f;
	}
}

uint32_t gm_load_bad;                           /* (the blocks not as SUMS.BIN has them, at the load: << 16 | the first's address >> 16) */
/* (docs/50) A file into the cart through work RAM: read from the disc a chunk at a time into tmp (64 KB of the V33's
   page C, the slave's tables later), copied into the cart by the CPU and read back, written again if not the same (3
   tries). Up to V30 the disc's sectors went straight from the CD block's port into the cart by the SH-2's DMA - on
   SAROO, which answers for the CD block and the cart from one FPGA, 56 of the cart's 64 KB blocks were not as loaded.
   The file's size, or -1. gm_cart_rewrites: chunks written again (the CREDITS page's CART line) */
volatile uint32_t gm_cart_rewrites;
uint32_t gm_saroo;                              /* (docs/51: SAROO found - its A-bus timing kept) */
static uint32_t cl_why, cl_at;                  /* (docs/51: why a cart_load failed, for the loading screen) */
static int cart_load(const char *name, uint32_t dst, uint32_t room, uint8_t *tmp, uint32_t tsz)
{
	jo_file f;
	cl_why = 1; cl_at = 0;
	if (!jo_fs_open(&f, name)) return -1;
	uint32_t size = (uint32_t)f.size; int ok = size > 0 && size <= room;
	if (!ok) { cl_why = 2; cl_at = size; }
	for (uint32_t off = 0; ok && off < size; ) {
		uint32_t n = size - off > tsz ? tsz : size - off, nw = (n + 3) >> 2;
		if (jo_fs_read_next_bytes(&f, (char *)tmp, n) != (int)n) { ok = 0; cl_why = 3; cl_at = off; break; }
		const uint32_t *s = (const uint32_t *)tmp; volatile uint32_t *d = (volatile uint32_t *)NC(dst + off);
		for (int tries = 0; ; tries++) {
			for (uint32_t i = 0; i < nw; i++) d[i] = s[i];
			uint32_t i = 0; while (i < nw && d[i] == s[i]) i++;
			if (i == nw) break;
			gm_cart_rewrites++;
			if (tries == 3) { ok = 0; cl_why = 4; cl_at = dst + off + i * 4; break; }
		}
		off += n;
	}
	jo_fs_close(&f);
	return ok ? (int)size : -1;
}
/* (docs/51) what failed: 1 not on the disc, 2 its size (bytes), 3 the disc's read (at byte), 4 the cart does not keep
   what is written (at address); and whether SAROO was found. Held: the program stops there. */
static void cart_fail(const char *name)
{
	static const char *const why[5] = { "", "NOT ON THE DISC", "SIZE", "DISC READ FAILED AT", "CART NOT KEEPING DATA AT" };
	jo_printf(2, 4, "%s: %s %08X", name, why[cl_why < 5 ? cl_why : 0], (unsigned)cl_at);
	jo_printf(2, 5, "CART WRITES REDONE %d%s", (int)gm_cart_rewrites, gm_saroo ? "  SAROO" : "");
	jo_core_run();
}
static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
/* (the pad and the menu, the high scores: as each of the program's frames starts - glue.c; menu.c, save.c) */
void gm_frame_hook(void) { static uint32_t n;
#ifdef STALL_TEST                                 /* (a test of the stop report: the master stands at its frame 800) */
#if STALL_TEST == 2                               /* (STALL_TEST=2: with the interrupts as they are - the blanks stop too) */
	if (n == 800) for (;;) { }
#elif STALL_TEST == 3                             /* (3: the interrupts masked - the slave's NMI finds the master, docs/32) */
	if (n == 800) { __asm__ volatile("ldc %0,sr" : : "r"(0xf0)); for (;;) { } }
#elif STALL_TEST == 4                             /* (4: an illegal instruction) */
	if (n == 800) __asm__ volatile(".word 0xfffd");
#elif STALL_TEST == 5                             /* (5: an address error - a long read at an odd address) */
	if (n == 800) { volatile uint32_t *q = (volatile uint32_t *)0x06080001u; gm_stat[15] = *q; }
#else
	if (n == 800) { __asm__ volatile("ldc %0,sr" : : "r"(0)); for (;;) { } }   /* (interrupts open: the blanks go on, as in a stall in the program) */
#endif
#endif
	gm_where_m = 5; gm_pad_frame(); gm_where_m = 6; gm_save_step(++n); gm_where_m = 4; }   /* (and the high scores' save: save.c) */

void jo_main(void)
{
	jo_core_init(JO_COLOR_Black);
	/* (the master's stack, GM_STACK_LOW-0x060FFC00 - Jo's link script has 16 KB, build.sh makes it 8: the reports show 0.6 KB
	   used, and RAM-H is the fast memory, docs/33: a pattern below where it is now; the stop report
	   shows how far down it has been, docs/31) */
	{ uint32_t sp; __asm__ volatile ("mov r15,%0" : "=r"(sp)); for (uint32_t a = GM_STACK_LOW; a + 256 < sp && a < 0x060FFC00u; a += 4) *(volatile uint32_t *)a = 0x5AA55AA5u; }
	*(volatile uint16_t *)0x257efffe = 1;                     /* the 4 MB RAM cart */
	(void)*(volatile uint32_t *)0x22400000;                   /* (the SCU's precaution 11: the A-bus registers written after a read of the A-bus has ended) */
	/* (docs/51) The A-bus timing Sega gives for the 4 MB cart - but not on SAROO: its firmware sets 0x38803880 (more waits
	   for its FPGA, CS0 and CS1) and NOPs this very write in every cart game it knows (game_patch.c: KOF97, Real Bout,
	   Marvel Super Heroes ...). Ours it does not know (no product number), so with 0x23301ff0 its cart and its own program
	   at 0x02000000 were read and written too fast: V30's LOAD BAD 56 and the address error in its save, V31's NO COLD.BIN.
	   SAROO answers "SR" (0x5253) at 0x25807000 (its FPGA, SSMaster.v). */
	gm_saroo = *(volatile uint16_t *)0x25807000 == 0x5253;
	if (!gm_saroo) *(volatile uint32_t *)0x25fe00b0 = 0x23301ff0;
	*(volatile uint32_t *)0x25fe00b8 = 0x00000013;
	int len = 0;
	uint8_t *v = (uint8_t *)NC(GM_V33);
	/* the loading screen (docs/30): LOAD.BIN, 320 x 240 words of 15-bit colour (tools/game/pack_load.py), on Jo's NBG1
	   bitmap (VDP2 VRAM 0x00000-0x3FFFF) behind the text, which is where it was. The letters blue, the first line
	   "R-Type Leo Loading v.<version>" (the owner, 5 Dec, V14). No file: a black screen. */
	if (jo_fs_read_file_ptr("LOAD.BIN", v, &len) && len == 320 * 240 * 2) {
		jo_img img; img.width = 320; img.height = 240; img.data = (jo_color *)v;
		jo_vdp2_set_nbg1_image(&img, 0, 0);
	}
	jo_set_printf_color_index(JO_COLOR_INDEX_Blue);
	jo_printf(2, 2, "Loading...");                    /* (the owner, 7 Dec, for the final build; the version is on the stop report and CREDITS) */
	len = 0;
	/* the effects first, through the V33's memory (before PRG.BIN): to the SCSP's RAM (snd.c) */
	jo_printf(2, 3, "READING SND.BIN ");
	if (!jo_fs_read_file_ptr("SND.BIN", v, &len)) len = 0;
	jo_printf(2, 4, "EFFECTS %d ", gm_snd_init(len ? v : 0, len));
	/* (docs/38: the SCSP's sample clock - V18 on the console had it at an eighth. Not 44,100 Hz within 2 %: said, 10 s
	   for a photograph - every sound will be slow and low, and the program cannot set it) */
	{ uint32_t gm_snd_clock(void); uint32_t hz = gm_snd_clock();
	  /* (the owner, 7 Dec: the clock line off the loading screen; the warning below stays - shown only when it is wrong) */
	  if (hz < 43218 || hz > 44982) { jo_printf(2, 6, "SOUND CLOCK WRONG: 44100 EXPECTED"); for (int w = 0; w < 600; w++) { while (!(VDP2_TVSTAT & 8)) { } while (VDP2_TVSTAT & 8) { } } jo_printf(2, 6, "                                 "); } }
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
	{ int l4 = 0, at = (gm_g3_len + 3) & ~3;
	  if (!jo_fs_read_file_ptr("G4.BIN", v + 0xd0000 + at, &l4) || at + l4 > 0x10000) l4 = 0;
	  gm_g4_len = l4; }
	/* (G2.BIN, for VDP2 VRAM 0x65000, held in the V33's pages E-F the same way: written at once it lay over the loading
	   text's screen - the characters all over the picture, docs/30) */
	jo_printf(2, 3, "READING G2.BIN  ");
	int g2_len = 0;
	if (!jo_fs_read_file_ptr("G2.BIN", v + 0xe0000, &g2_len) || g2_len > 0x80000 - 0x65000) { jo_printf(2, 4, "NO G2.BIN"); jo_core_run(); return; }
	jo_printf(2, 3, "READING COLD.BIN");
	if ((len = cart_load("COLD.BIN", 0x02400000u, GM_G_AT - 0x02400000u, v + 0xc0000, 0x10000)) < 0) { cart_fail("COLD.BIN"); return; }
	int cold_len = len;
	jo_printf(2, 3, "READING G.BIN   ");
	if ((len = cart_load("G.BIN", GM_G_AT, GM_G_END - GM_G_AT, v + 0xc0000, 0x10000)) < 0) { cart_fail("G.BIN"); return; }
	if (be32((const uint8_t *)NC(GM_G_AT)) != 0x52544732) { jo_printf(2, 4, "G.BIN NOT RTG2"); jo_core_run(); return; }
	int g_len = len;
	jo_printf(2, 4, "FILES READ");
	/* (the memory's sums, docs/31: kept, and held against the build's - SUMS.BIN, for the ROM and the cart's two files) */
	mrg_a[0] = 0x06004000u; mrg_n[0] = (uint32_t)_etext - 0x06004000u;
	mrg_a[1] = GM_V33; mrg_n[1] = 0xc0000;
	mrg_a[2] = 0x02400000u; mrg_n[2] = (uint32_t)cold_len;
	mrg_a[3] = GM_G_AT; mrg_n[3] = (uint32_t)g_len;
	jo_printf(2, 3, "CHECKING MEMORY ");
	gm_mem_check(1);
	gm_fine_set();
#ifdef PG_TEST_FLIP                             /* (a test of pg.c's check and repair, docs/35: bit 4 of a word changed every 64 KB of the store) */
	for (uint32_t a = 0x100; a < (uint32_t)cold_len; a += 0x10000) { volatile uint16_t *w = (volatile uint16_t *)NC(0x02400000u + a); *w = (uint16_t)(*w ^ 0x10); }
#endif
	{ static uint32_t fs[100]; int fl = 0, n0 = (int)((mrg_n[0] + 0xffff) >> 16), nb = 0, bad = 0; uint32_t first = 0;
	  for (int r = 1; r < 4; r++) nb += (int)((mrg_n[r] + 0xffff) >> 16);
	  if (jo_fs_read_file_ptr("SUMS.BIN", fs, &fl) && fl == 4 * nb && n0 + nb <= 100) {
		int k = n0;
		for (int r = 1; r < 4; r++) for (uint32_t o = 0; o < mrg_n[r]; o += 0x10000, k++)
			if (gm_msum[k] != fs[k - n0]) { if (!bad) first = (mrg_a[r] + o) >> 16; bad++; gm_msum[k] = fs[k - n0]; }
		if (bad) { jo_printf(2, 4, "MEMORY BAD: %d BLOCKS, FIRST %x0000", bad, (int)first); for (int w = 0; w < 600; w++) { while (!(VDP2_TVSTAT & 8)) { } while (VDP2_TVSTAT & 8) { } } }   /* (10 s: a photograph) */
		else { jo_printf(2, 4, "MEMORY RIGHT"); for (int w = 0; w < 90; w++) { while (!(VDP2_TVSTAT & 8)) { } while (VDP2_TVSTAT & 8) { } } }   /* (1.5 s: read) */
	  } else jo_printf(2, 4, "NO SUMS.BIN ");
	  gm_load_bad = (uint32_t)bad << 16 | first; }
	gm_save_init();                                           /* (the high scores saved before: save.c) */
	jo_core_tv_off();                                         /* (the loading picture's last lines are where G3.BIN goes) */
	for (int i = 0; i < ((gm_g3_len + 3) & ~3) + gm_g4_len; i += 2) *(volatile uint16_t *)(GM_G3_VRAM + i) = (uint16_t)(v[0xd0000 + i] << 8 | v[0xd0001 + i]);
	for (int i = 0; i < g2_len; i += 2) *(volatile uint16_t *)(GM_G2_VRAM + i) = (uint16_t)(v[0xe0000 + i] << 8 | v[0xe0001 + i]);
	for (uint32_t i = 0xd0000; i < 0xfb000; i += 4) *(uint32_t *)(v + i) = 0;
	vdp_init();
	gm_menu_init();
	gm_stat[7] = 1;
	jo_core_exec_on_slave(slave_main);
	gm_stat[7] = 2;
	gm_run();
}
