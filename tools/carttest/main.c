/* The RAM cart's test (docs/34). V14 and V15 stopped on the console with single bits of the 4 MB cart's contents not as
   loaded (bit 4 of 16-bit words, the same 4 KB blocks in both builds). This disc has no game data: it fills the cart
   with a pattern and reads it back - at once; after 30 s of nothing, of both CPUs reading a small part of the cart, of
   both at the B-bus (VDP2's and VDP1's VRAM, the sound RAM), of both at once; read over and over; through the cache
   (16-byte fills, as code is fetched) - and shows, for each: words wrong (E), of those right when read again at once (T: a read's
   fault, not the memory's), the bits wrong (16-bit view), the first address, and the AND / OR of all wrong addresses.
   Jo Engine; the cart set as libyaul's dram_cart_init does (docs/33: the A-bus registers after a read of the A-bus). */
#include <jo/jo.h>
#include <stdint.h>
#define NC(p) ((uint32_t)(p) | 0x20000000u)
#define CART 0x02400000u
#define WORDS (0x400000u / 4)
#define TVSTAT (*(volatile uint16_t *)0x25F80004)
struct res { uint32_t e, t, bits, first, aand, aor; };
static struct res R[12];
static volatile uint32_t slave_job, slave_laps;   /* (read and written past the cache) */
#define SV(v) (*(volatile uint32_t *)NC(&(v)))

static inline uint32_t pat(uint32_t i, uint32_t seed) { uint32_t x = (i + seed) * 2654435761u; x ^= x >> 15; x *= 0x2c1b3c6du; x ^= x >> 13; return x; }
static void fill(uint32_t seed) { volatile uint32_t *p = (volatile uint32_t *)NC(CART); for (uint32_t i = 0; i < WORDS; i++) p[i] = pat(i, seed); }
static void check(uint32_t seed, struct res *r, uint32_t base, uint32_t from, uint32_t to)
{
	volatile uint32_t *p = (volatile uint32_t *)base;
	for (uint32_t i = from; i < to; i++) {
		uint32_t w = pat(i, seed), v = p[i];
		if (v == w) continue;
		uint32_t v2 = *(volatile uint32_t *)(NC(CART) + 4 * i), a = CART + 4 * i, x = v ^ w;
		if (!r->e) { r->first = a; r->aand = a; }
		r->e++; if (v2 == w) r->t++;
		r->bits |= (x >> 16) | (x & 0xffff); r->aand &= a; r->aor |= a;
	}
}
static void wait_s(int s) { for (int n = 0; n < 60 * s; n++) { while (TVSTAT & 8) { } while (!(TVSTAT & 8)) { } } }
static void show(int row, const char *name, const struct res *r)
{
	jo_printf(1, 3 + 2 * row, "%-13s E %06x T %06x B %04x", name, (int)r->e, (int)r->t, (int)r->bits);
	jo_printf(1, 4 + 2 * row, "  AT %08x AND %08x OR %08x", (int)r->first, (int)r->aand, (int)r->aor);
}
/* the load. Bit 0: the A-bus - the cart's first 64 KB read over and over (the rest of the cart is left to the SCU's
   refresh). Bit 1: the B-bus - VDP2's VRAM read (in display: waits for the CPU's timing), VDP1's VRAM read and written,
   the sound RAM read. On the slave (slave_work) and on the master (load, for a time). */
static uint32_t sink;
static void load_step(uint32_t j)
{
	if (j & 1) { volatile uint32_t *c = (volatile uint32_t *)NC(CART); uint32_t s = 0; for (int i = 0; i < 16384; i++) s += c[i]; sink += s; }
	if (j & 2) {
		volatile uint32_t *v2 = (volatile uint32_t *)0x25E00000, *v1 = (volatile uint32_t *)0x25C70000, *sr = (volatile uint32_t *)0x25A40000; uint32_t s = 0;
		for (int i = 0; i < 4096; i++) { s += v2[i * 31 & 0x1ffff]; v1[i & 1023] = s; s += v1[(i + 7) & 1023] + sr[i & 1023]; }
		sink += s;
	}
}
static void slave_work(void) { for (;;) { uint32_t j = SV(slave_job); if (!j) return; load_step(j); SV(slave_laps) = SV(slave_laps) + 1; } }
/* <s> seconds of load <j> on both CPUs, then the whole cart checked (by the master alone) */
static void load_test(int row, const char *name, uint32_t seed, uint32_t j, int s)
{
	fill(seed);
	SV(slave_laps) = 0; SV(slave_job) = j; if (j) jo_core_exec_on_slave(slave_work);
	for (int n = 0; n < 60 * s; ) { if (j) load_step(j); int b = TVSTAT & 8; static int was; if (b && !was) n++; was = b; }
	SV(slave_job) = 0; if (j) jo_core_wait_for_slave();
	check(seed, &R[row], NC(CART), 0, WORDS); show(row, name, &R[row]);
}
static void asr(uint32_t v) { (void)*(volatile uint32_t *)NC(CART); *(volatile uint32_t *)0x25fe00b0 = v; }

void jo_main(void)
{
	jo_core_init(JO_COLOR_Black);
	uint8_t id0 = *(volatile uint8_t *)0x24ffffff;
	*(volatile uint16_t *)0x257efffe = 1;
	asr(0x23301ff0);
	*(volatile uint32_t *)0x25fe00b8 = 0x00000013;
	uint8_t id1 = *(volatile uint8_t *)0x24ffffff;
	jo_printf(1, 1, "RAM CART TEST V1   ID %02x / %02x", (int)id0, (int)id1);
	jo_printf(1, 27, "ABOUT 5 MINUTES - THEN PHOTOGRAPH");
	/* 0: written, read at once */
	fill(1); check(1, &R[0], NC(CART), 0, WORDS); show(0, "0 WRITE READ", &R[0]);
	/* 1-4: 30 s each - nothing; the A-bus busy; the B-bus busy; both - then read */
	load_test(1, "1 IDLE 30 S", 2, 0, 30);
	load_test(2, "2 A-BUS 30 S", 3, 1, 30);
	load_test(3, "3 B-BUS 30 S", 4, 2, 30);
	load_test(4, "4 BOTH 30 S", 5, 3, 30);
	/* 5: read eight times over; 6: four times through the cache (16-byte fills: the way code is fetched) */
	for (int k = 0; k < 8; k++) check(5, &R[5], NC(CART), 0, WORDS);
	show(5, "5 READ X 8", &R[5]);
	for (int k = 0; k < 4; k++) check(5, &R[6], CART, 0, WORDS);
	show(6, "6 CACHE X 4", &R[6]);
	/* 7: the B-bus busy again, 30 s, with the A-bus at 15 waits a cycle (3 is Sega's setting for the cart) */
	asr(0x2ff01ff0); load_test(7, "7 B-BUS W 15", 6, 2, 30); asr(0x23301ff0);
	/* 8: both, 90 s */
	load_test(8, "8 BOTH 90 S", 7, 3, 90);
	jo_printf(1, 27, "DONE - PLEASE PHOTOGRAPH THIS    ");
	jo_core_run();
}
