/* bench_glue.c - the translated code's surroundings for the Saturn timing build (tools/bench, docs/07): the state,
   the replay of a window exported by xcheck (EXPORT=): its I/O log, its interrupt schedule and the wait loop's skip,
   as the PC checker does them; the master SH-2's free-running timer (FRT, the clock / 128) read at each interrupt. */
#include "rt.h"
#include "bench.h"

struct v33_state v33;
#ifdef V33_EPAGE
#ifndef V33_E_AT
uint8_t v33_e[V33_HWSIZE] __attribute__((aligned(16)));
#endif   /* (the window of the V33's RAM in RAM-H, rt.h) */
#endif
const uint8_t v33_parity[256] = {
#define P2(n) n, n ^ 1, n ^ 1, n
#define P4(n) P2(n), P2(n ^ 1), P2(n ^ 1), P2(n)
#define P6(n) P4(n), P4(n ^ 1), P4(n ^ 1), P4(n)
	P6(1), P6(0), P6(0), P6(1)
};
#if !defined(V33_CSTATE) && !defined(BENCH_GAME)   /* (shgen.py's code keeps them in the state struct: the makefile's --defsym) */
v33_count_t v33_icount, v33_stop_at, v33_irq_at = 0xffffffffu;
uint32_t v33_icount2, v33_stop_at2 = 0xffffffffu;   /* (shgen --count2: a second count, its cost measured) */
#endif
extern uint16_t v33_idle_ps, v33_idle_ip;
void v33_tables(void);
void v33_run(int (*stop)(void));

/* the window being replayed (bench.c sets it) */
const uint32_t *bw_irq; uint32_t bw_nirq, bw_iirq;          /* (icount, vector) pairs */
const uint32_t *bw_io; uint32_t bw_nio, bw_iio;             /* W<<24 | port<<16 | data */
uint32_t bw_bad;                                            /* replay mismatches, fallbacks */
uint32_t bw_tick[BENCH_MAXIRQ]; uint8_t bw_vec[BENCH_MAXIRQ];   /* FRT ticks from one interrupt to the next */
static uint16_t frt_last;

#define FRT_TCR (*(volatile uint8_t *)0xfffffe16)
#define FRT_FRCH (*(volatile uint8_t *)0xfffffe12)
#define FRT_FRCL (*(volatile uint8_t *)0xfffffe13)
static inline uint16_t frt(void) { uint8_t h = FRT_FRCH; return (uint16_t)(h << 8 | FRT_FRCL); }
void bench_frt_start(void) { FRT_TCR = (FRT_TCR & ~3) | 2; frt_last = frt(); }   /* the clock / 128 (V6: / 32 wrapped at 2.1 M cycles) */
uint32_t bench_frt_since(void) { return (uint16_t)(frt() - frt_last); }

void v33_wb_slow(uint32_t a, uint8_t d)
{
	a &= 0xfffff;
	if (a < 0xc0000 || a >= 0xffff0) return;
	v33_mem[a ^ 1] = d;
}
#ifdef BENCH_GAME
/* (the game's way: the interrupts come at other places than in MAME, so the reads are replayed port by port - each
   port's reads in their order; writes are not checked) */
static uint32_t io_cur[128];
static uint32_t io_next(int w, uint32_t p)
{
	if (w) return 0;
	uint32_t k = (p & 0xfe) >> 1, i = io_cur[k];
	while (i < bw_nio && ((bw_io[i] >> 24) != 0 || ((bw_io[i] >> 16) & 0xfe) != (p & 0xfe))) i++;
	if (i >= bw_nio) { bw_bad++; return 0xffff; }
	io_cur[k] = i + 1;
	return bw_io[i] & 0xffff;
}
void bench_io_reset(void) { for (int i = 0; i < 128; i++) io_cur[i] = 0; }
#else
static uint32_t io_next(int w, uint32_t p)
{
	if (bw_iio >= bw_nio) { bw_bad++; return 0xffff; }
	uint32_t e = bw_io[bw_iio++];
	if ((int)(e >> 24) != w || ((e >> 16) & 0xff) != (p & 0xfe)) bw_bad++;
	return e & 0xffff;
}
void bench_io_reset(void) { }
#endif
uint16_t io_rw(uint32_t p) { return (uint16_t)io_next(0, p); }
uint8_t io_rb(uint32_t p) { uint32_t d = io_next(0, p); return (uint8_t)((p & 1) ? d >> 8 : d); }
void io_ww(uint32_t p, uint16_t d) { (void)d; io_next(1, p); }
void io_wb(uint32_t p, uint8_t d) { (void)d; io_next(1, p); }
uint32_t bw_fb;
#ifdef BENCH_GAME
static int game_end;
void v33_fallback(uint32_t linear) { bw_fb = linear; bw_bad += 0x10000; v33_unwind = 1; game_end = 1; }
#else
void v33_fallback(uint32_t linear) { bw_fb = linear; bw_bad += 0x10000; v33_unwind = 1; v33_stop_at = 0; }
#endif

#ifdef BENCH_GAME
/* the game build's way (docs/12): no count; the next interrupt of the window is raised when the game waits for one
   (its wait loop), so a frame is the work from one interrupt to the wait - the window's I/O replayed in order. After
   the last, the next wait ends the window. */
int v33_irq_vector(void)
{
	uint16_t now = frt();
	if (bw_iirq < BENCH_MAXIRQ) bw_tick[bw_iirq] = (uint16_t)(now - frt_last);
	frt_last = now;
	int vec = (int)bw_irq[2 * bw_iirq + 1];
	if (bw_iirq < BENCH_MAXIRQ) bw_vec[bw_iirq] = (uint8_t)vec;
	bw_iirq++;
	v33_irq_flag = 0;
	return vec;
}
void v33_idle(void)
{
	if (v33_irq_flag) return;
	if (bw_iirq < bw_nirq) { v33_irq_flag = 1; return; }
	game_end = 1; v33_unwind = 1;
}
static int bench_stop(void) { return game_end; }
void bench_run(void) { game_end = 0; v33_irq_flag = 0; bench_io_reset(); v33_run(bench_stop); }
#else
int v33_irq_vector(void)
{
	uint16_t now = frt();
	if (bw_iirq < BENCH_MAXIRQ) bw_tick[bw_iirq] = (uint16_t)(now - frt_last);
	frt_last = now;
	int vec = (int)bw_irq[2 * bw_iirq + 1];
	if (bw_iirq < BENCH_MAXIRQ) bw_vec[bw_iirq] = (uint8_t)vec;
	bw_iirq++;
	v33_irq_at = bw_iirq < bw_nirq ? bw_irq[2 * bw_iirq] : 0xffffffffu;
	return vec;
}
void v33_idle(void)
{
	uint32_t due = bw_iirq < bw_nirq ? bw_irq[2 * bw_iirq] : v33_stop_at;
	if (due <= v33_icount) return;
	uint32_t a = V33_SSB + 0x32;
	if ((rb(a) | rb(a + 1) << 8) < 2) return;
	if (bw_iirq < bw_nirq) v33_icount += ((due - v33_icount + 1) / 2) * 2;
	else v33_icount += ((due - v33_icount) / 2) * 2;
}
static int bench_stop(void) { return v33_icount >= v33_stop_at; }
void bench_run(void) { v33_run(bench_stop); }
#endif
