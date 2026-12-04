/* main.c - R-Type Leo Saturn, the timing build (docs/07): runs the translated V33 code over the test windows the PC
   checker exported (W*.BIN on the CD: never in the repository - game data) and shows, for each, the SH-2 cycles of
   its busiest frame, measured with the master SH-2's FRT. Jo Engine (johannes-fetz/joengine) for the boot, the CD and
   the text. */
#include <jo/jo.h>
#include "rt.h"
#include "bench.h"

extern const uint32_t *bw_irq, *bw_io; extern uint32_t bw_nirq, bw_iirq, bw_nio, bw_iio, bw_bad;
extern uint32_t bw_tick[]; extern uint8_t bw_vec[];
extern uint16_t v33_idle_ps, v33_idle_ip;
void v33_tables(void);
void bench_run(void);
void bench_frt_start(void);

volatile struct bench_out bench_out __attribute__((used));
/* V5: one disc a configuration (build.sh EXTRA=-DBENCH_CFG_ID=n, docs/09) */
#ifndef BENCH_CFG_ID
#define BENCH_CFG_ID 0
#endif
static const char bench_cfg[2] = { BENCH_CFG_ID >= 1 && BENCH_CFG_ID <= 26 ? 'A' + BENCH_CFG_ID - 1 : '-', 0 };
static const char *const wins[] = { "W29552.BIN", "W37400.BIN", "W61680.BIN", "W49592.BIN", "W6029.BIN", "W43135.BIN",
	"W53648.BIN", "W24315.BIN", "W33362.BIN", "W16264.BIN", "W3704.BIN", "W15957.BIN" };
#define NWIN ((int)(sizeof wins / sizeof wins[0]))
#define STAGE ((uint8_t *)0x22500000)          /* (the cart, without the cache) */
#ifndef V33_AT
#define V33_AT 0x026f0000                      /* v33_mem: the 4 MB cart (docs/07); 0x00200000: the low work RAM (docs/12) */
#endif
#define V33MEM_NC ((uint8_t *)(0x20000000 | V33_AT))   /* (v33_mem without the cache) */
#define V33MEM_LEN (V33_AT == 0x00200000 ? 0x100000 : 0x110000)   /* (the low work RAM repeats itself after 1 MB) */

static uint32_t be(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static void regs_in(const uint8_t *p)
{
	for (int i = 0; i < 8; i++) v33.w[i] = be(p + 4 * i);
	for (int i = 0; i < 4; i++) v33.s[i] = be(p + 32 + 4 * i);
	v33.ip = (uint16_t)be(p + 48);
	v33.SignVal = (int32_t)be(p + 52); v33.AuxVal = be(p + 56); v33.OverVal = be(p + 60); v33.ZeroVal = be(p + 64);
	v33.CarryVal = be(p + 68); v33.ParityVal = be(p + 72);
	v33.TF = (uint8_t)be(p + 76); v33.IF = (uint8_t)be(p + 80); v33.DF = (uint8_t)be(p + 84); v33.MF = (uint8_t)be(p + 88);
	v33.no_int = (uint8_t)be(p + 92);
}
static int regs_same(const uint8_t *p)
{
	for (int i = 0; i < 8; i++) if (v33.w[i] != be(p + 4 * i)) return 0;
	for (int i = 0; i < 4; i++) if (v33.s[i] != be(p + 32 + 4 * i)) return 0;
	return v33.ip == (uint16_t)be(p + 48);
}
static void purge_cache(void) { volatile uint8_t *ccr = (volatile uint8_t *)0xfffffe92; *ccr = (uint8_t)(*ccr | 0x10); }

static void bench_one(int k)
{
	volatile struct bench_win *r = &bench_out.w[k];
	int len = 0;
	r->id = k;
	if (!jo_fs_read_file_ptr(wins[k], STAGE, &len) || be(STAGE) != 0x52544c42) { r->ok = 2; return; }
	uint32_t stop = be(STAGE + 8), nirq = be(STAGE + 12), nio = be(STAGE + 16);
	const uint8_t *p = STAGE + 20;
	regs_in(p); p += 24 * 4;
	bw_irq = (const uint32_t *)p; bw_nirq = nirq; p += 8 * nirq;
	bw_io = (const uint32_t *)p; bw_nio = nio; p += 4 * nio;
	for (uint32_t i = 0; i < V33MEM_LEN; i += 4) *(uint32_t *)(V33MEM_NC + i) = *(const uint32_t *)(p + i);
	const uint8_t *end = p + 0x110000;
#ifdef V33_EPAGE
	for (uint32_t i = 0; i < V33_HWSIZE; i += 4) *(uint32_t *)(v33_e + i) = *(const uint32_t *)(p + V33_HWLO + i);
#endif
	purge_cache();
	bw_iirq = bw_iio = bw_bad = 0;
#ifndef BENCH_GAME
	v33_icount = 0; v33_stop_at = stop; v33_irq_at = nirq ? bw_irq[0] : 0xffffffffu;
#else
	(void)stop;
#endif
	v33_unwind = 0; v33_resume = 0;
	v33_idle_ps = 0x3000; v33_idle_ip = 0x078c;
	uint32_t sr; __asm__ volatile ("stc sr,%0" : "=r"(sr)); __asm__ volatile ("ldc %0,sr" :: "r"(sr | 0xf0));
	bench_frt_start();
	bench_run();
	__asm__ volatile ("ldc %0,sr" :: "r"(sr));
	/* frames: from one vector-10 interrupt to the next (the first one partial, not counted) */
	uint32_t n = bw_iirq < BENCH_MAXIRQ ? bw_iirq : BENCH_MAXIRQ, cur = 0, nf = 0, worst = 0, sum = 0, total = 0, seen = 0;
	for (uint32_t i = 0; i < n; i++) {
		cur += bw_tick[i]; total += bw_tick[i];
		if (bw_vec[i] == 10) { if (seen) { nf++; sum += cur; if (cur > worst) worst = cur; } seen = 1; cur = 0; }
	}
	r->frames = nf; r->worst = worst * 128; r->mean = nf ? sum / nf * 128 : 0; r->total = total * 128;
	for (uint32_t i = 0; i < n; i++) if (bw_tick[i] > 60000) r->ok = 3;   /* an interval near the timer's wrap: not measured */
#ifdef BENCH_GAME
	(void)end; (void)regs_same;     /* (the game's way: not the window's exact end - every interrupt taken is the test) */
	if (r->ok != 3) r->ok = bw_iirq == bw_nirq && (bw_bad >> 16) == 0; r->bad = bw_bad; r->nirq = bw_iirq;
#else
	if (r->ok != 3) r->ok = regs_same(end) && bw_bad == 0; r->bad = bw_bad; r->nirq = bw_iirq;
#endif
}

/* V4: what a memory access costs on the console - cycles a loop turn (FRT, the clock / 8), interrupts off:
   a read that misses the cache (16-byte steps over 64 KB), a read that hits (2-byte steps over 1 KB, again and again),
   a 16-bit write (2-byte steps), an empty turn. Each 4,096 turns. */
static uint16_t hw_buf[2048] __attribute__((aligned(16)));
static uint32_t mb_t[8];
#define FRT8() ({ uint8_t h_ = *(volatile uint8_t *)0xfffffe12; (uint16_t)(h_ << 8 | *(volatile uint8_t *)0xfffffe13); })
static uint32_t mb_run(int kind, uintptr_t base)
{
	volatile uint8_t *tcr = (volatile uint8_t *)0xfffffe16; *tcr = (uint8_t)(*tcr & ~3);   /* the clock / 8 */
	uint32_t sr; __asm__ volatile ("stc sr,%0" : "=r"(sr)); __asm__ volatile ("ldc %0,sr" :: "r"(sr | 0xf0));
	purge_cache();
	uint32_t acc = 0; uint16_t t0 = FRT8();
	if (kind == 0) for (uint32_t i = 0; i < 4096; i++) acc += *(volatile uint16_t *)(base + (i << 4));
	else if (kind == 1) for (uint32_t i = 0; i < 4096; i++) acc += *(volatile uint16_t *)(base + ((i << 1) & 1023));
	else if (kind == 2) for (uint32_t i = 0; i < 4096; i++) *(volatile uint16_t *)(base + ((i << 1) & 1023)) = (uint16_t)i;
	else for (uint32_t i = 0; i < 4096; i++) __asm__ volatile ("" ::: "memory");
	uint16_t t1 = FRT8();
	__asm__ volatile ("ldc %0,sr" :: "r"(sr));
	(void)acc;
	return (uint32_t)(uint16_t)(t1 - t0) * 8 * 100 / 4096;     /* cycles a turn x 100 */
}
static void microbench(int y)
{
	static const char *const nm[3] = { "RAM-H", "RAM-L", "CART " };
	const uintptr_t rd[3] = { 0x06004000, 0x00200000, 0x02400000 };       /* (the program, the low work RAM's code, the cart) */
	const uintptr_t wr[3] = { (uintptr_t)hw_buf, 0x002f0000, 0x02600000 };
	jo_printf(3, y, "%s CYC x100  MISS   HIT WRITE", bench_cfg);
	for (int r = 0; r < 3; r++) {
		uint32_t a = mb_run(0, rd[r]), b = mb_run(1, rd[r]), c = mb_run(2, wr[r]);
		jo_printf(3, y + 1 + r, "%s %s %5d %5d %5d", bench_cfg, nm[r], (int)a, (int)b, (int)c);
		mb_t[3 * r] = a; mb_t[3 * r + 1] = b; bench_out.mb[3 * r] = a; bench_out.mb[3 * r + 1] = b; bench_out.mb[3 * r + 2] = c;
	}
	bench_out.mb[9] = mb_run(3, 0);
	jo_printf(3, y + 4, "%s EMPTY LOOP %d", bench_cfg, (int)bench_out.mb[9]);
}

void jo_main(void)
{
	jo_core_init(JO_COLOR_Black);
	/* the 4 MB RAM cart (as libyaul's dram_cart_init), enabled here and kept away from jo_malloc() (its RAM_CARD module
	   would hand it out). V3: its ID read before and after, and a write / read test of its RAM, shown */
	uint8_t id0 = *(volatile uint8_t *)0x24ffffff;
	*(volatile uint16_t *)0x257efffe = 1;
	*(volatile uint32_t *)0x25fe00b0 = 0x23301ff0;
	*(volatile uint32_t *)0x25fe00b8 = 0x00000013;
	uint8_t id1 = *(volatile uint8_t *)0x24ffffff;
	static const uint32_t at[4] = { 0x22400000, 0x22500000, 0x22600000, 0x227ffff0 };
	int ramok = 0;
	for (int i = 0; i < 4; i++) *(volatile uint32_t *)at[i] = 0x5a5a0000u + i;
	for (int i = 0; i < 4; i++) ramok += *(volatile uint32_t *)at[i] == 0x5a5a0000u + (uint32_t)i;
	jo_printf(3, 26, "CART ID %x / %x, RAM TEST %d OF 4", (int)id0, (int)id1, ramok);
	if (ramok != 4) { jo_printf(3, 27, "NO WORKING 4 MB RAM CART: STOPPED"); jo_core_run(); return; }
	bench_out.magic = 0x42454e43; bench_out.done = 0; bench_out.nwin = NWIN;
	v33_tables();
	jo_printf(3, 2, "RTYPE LEO SATURN TIMING V6 %s", bench_cfg);
	jo_printf(3, 3, "SH-2 CYCLES: BUSIEST FRAME / MEAN");
	for (int k = 0; k < NWIN; k++) {
		bench_one(k);
		volatile struct bench_win *r = &bench_out.w[k];
		jo_printf(3, 5 + k, "%s %-10s %7d %7d %s", bench_cfg, wins[k], (int)r->worst, (int)r->mean, r->ok == 1 ? "OK" : r->ok == 2 ? "NO FILE" : r->ok == 3 ? "OVER" : "NG");
	}
	bench_out.done = 1;
#ifdef BENCH_GAME
	jo_printf(3, 6 + NWIN, "FRAME 447,000 (GAME BUILD, NO COUNT)");
#else
	jo_printf(3, 6 + NWIN, "FRAME 447,000 (COUNT INCLUDED ~15%%)");
#endif
	microbench(7 + NWIN);
	bench_out.done = 2;   /* (the memory test too) */
	jo_printf(3, 24, "PLEASE PHOTOGRAPH THIS SCREEN");
	jo_core_run();
}
