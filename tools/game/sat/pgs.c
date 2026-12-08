/* pgs.c - R-Type Leo Saturn, the game build: what pg.c (tools/v33: the translated code that is not always in RAM,
   docs/35) needs of the Saturn.
   - The A-bus lock. The cart and the CD block are both on the A-bus. Sega's FAQ: "program so that reads from the CD
     and reads from the cartridge do not overlap" - up to V15 the slave talked to the CD block while the master ran its
     code from the cart, and the cart's contents changed on the console (docs/33, docs/34). Now every read of the cart
     (the master's pieces, the slave's graphics) and every command to the CD block (the slave's songs) is made with the
     lock held: a byte both CPUs test and set with TAS past their caches (the bus is not let go during a TAS).
   - The repair. A piece or a block of the resume table whose sums are wrong after three reads is read again from
     COLD.BIN on the disc, into the cart. The slave stops talking to the CD block first (snd.c gm_cd_hold) and starts
     the song again after: the CD plays its music unless data is being loaded.
   - No way on (a piece wrong on the disc too, no room in the cache): an illegal instruction with the reason in R4 and
     its value in R5 - main.c's exception handler keeps the registers for the stop report. */
#include <jo/jo.h>
#include "game.h"

#define NC(p) ((uint32_t)(p) | 0x20000000u)
static volatile uint8_t abus;
void gm_abus_lock(void)
{
	volatile uint8_t *l = (volatile uint8_t *)NC(&abus); int got;
	do { __asm__ volatile ("tas.b\t@%1\n\tmovt\t%0" : "=r"(got) : "r"(l) : "t", "memory"); } while (!got);
}
void gm_abus_unlock(void) { *(volatile uint8_t *)NC(&abus) = 0; }

volatile uint32_t gm_cd_hold;                   /* 1: the master reads the disc - the slave leaves the CD block alone (snd.c) */
volatile uint32_t gm_cd_ack;                    /* the slave has seen it */
volatile uint32_t gm_repairs, gm_repair_bad, gm_far_reads, gm_disc_reads, gm_disc_bad;
/* a file's bytes from the disc while the game runs: n1 bytes at off to d1, the next n2 to d2 (0: none) */
static int disc_read(const char *name, uint32_t off, uint32_t n1, void *d1, uint32_t n2, void *d2)
{
	jo_file f; int ok = 0;
	extern volatile uint32_t gm_where_m; uint32_t was = gm_where_m;
	gm_where_m = 8;                              /* (the game stands on purpose: main.c's reports of a stop wait - docs/36) */
	*(volatile uint32_t *)NC(&gm_cd_hold) = 1;
	for (uint32_t v0 = *(volatile uint32_t *)NC(&gm_vbl); !*(volatile uint32_t *)NC(&gm_cd_ack) && *(volatile uint32_t *)NC(&gm_vbl) - v0 < 30; ) { }
	gm_abus_lock();
	if (jo_fs_open(&f, name)) {
		if ((!off || jo_fs_seek_forward(&f, off)) && jo_fs_read_next_bytes(&f, (char *)d1, n1) == (int)n1 &&
		    (!n2 || jo_fs_read_next_bytes(&f, (char *)d2, n2) == (int)n2)) ok = 1;
		jo_fs_close(&f);
	}
	gm_abus_unlock();
	*(volatile uint32_t *)NC(&gm_cd_hold) = 2;   /* (the slave starts the song again and clears both) */
	gm_where_m = was;
	return ok;
}
/* (docs/45) a piece or a block of the resume table from COLD.BIN on the disc straight into RAM - the cart's copy still
   wrong after its repair: V24 stopped on the console there (a piece of the cart wrong after a repair). The lines of
   d1's place are thrown away after, as gm_far_read's */
int gm_disc_read(uint32_t off, void *d1, uint32_t n1, void *d2, uint32_t n2)
{
	int ok = disc_read("COLD.BIN", off, n1, d1, n2, d2);
	for (uint32_t a = (uint32_t)d1 & 0x1ffffff0u, e = ((uint32_t)d1 & 0x1fffffffu) + n1; a < e; a += 16) *(volatile uint32_t *)(0x40000000u | a) = 0;
	if (n2) for (uint32_t a = (uint32_t)d2 & 0x1ffffff0u, e = ((uint32_t)d2 & 0x1fffffffu) + n2; a < e; a += 16) *(volatile uint32_t *)(0x40000000u | a) = 0;
	gm_disc_reads++; if (!ok) gm_disc_bad++;
	return ok;
}
int gm_cart_repair(uint32_t off, uint32_t n)
{
#ifdef REPAIR_TEST_NOFIX                         /* (a test, docs/45: the repair said done and nothing written - the pieces from the disc into RAM) */
	gm_repairs++; (void)n; (void)off; return 1;
#endif
	/* (docs/50: through a buffer on the master's stack, a KB at a time, each written by the CPU and read back - not the
	   CD block's port straight into the cart, which SAROO did not keep. The file opened once, as disc_read) */
	int ok = 0;
	jo_file f;
	extern volatile uint32_t gm_where_m; uint32_t was = gm_where_m;
	gm_where_m = 8;
	*(volatile uint32_t *)NC(&gm_cd_hold) = 1;
	for (uint32_t v0 = *(volatile uint32_t *)NC(&gm_vbl); !*(volatile uint32_t *)NC(&gm_cd_ack) && *(volatile uint32_t *)NC(&gm_vbl) - v0 < 30; ) { }
	gm_abus_lock();                              /* (the cart and the CD block: never together - above) */
	if (jo_fs_open(&f, "COLD.BIN")) {
		if (!off || jo_fs_seek_forward(&f, off)) {
			ok = 1;
			for (uint32_t done = 0; ok && done < n; ) {
				uint32_t b[256], k = n - done > sizeof b ? sizeof b : n - done, at = 0x02400000u + off + done;
				if (jo_fs_read_next_bytes(&f, (char *)b, k) != (int)k) { ok = 0; break; }
				const uint8_t *bb = (const uint8_t *)b;
				for (int tries = 0; ; tries++) {
					uint32_t i = 0, same = 1;
					if (!(at & 3)) for (; i + 4 <= k; i += 4) *(volatile uint32_t *)NC(at + i) = b[i >> 2];   /* (longs where it can, the rest by bytes) */
					for (uint32_t m = i; m < k; m++) *(volatile uint8_t *)NC(at + m) = bb[m];
					for (uint32_t m = 0; m < k && same; m++) same = *(volatile uint8_t *)NC(at + m) == bb[m];
					if (same) break;
					if (tries == 3) { ok = 0; break; }
				}
				done += k;
			}
		}
		jo_fs_close(&f);
	}
	gm_abus_unlock();
	*(volatile uint32_t *)NC(&gm_cd_hold) = 2;
	gm_where_m = was;
	/* (the master's cache may hold lines of the old bytes - pg.c's first read of a piece goes through it: thrown away) */
	for (uint32_t c = (0x02400000u + off) & ~15u, e = 0x02400000u + off + n; c < e; c += 16) *(volatile uint32_t *)(0x40000000u | c) = 0;
	gm_repairs++; if (!ok) gm_repair_bad++;
	return ok;
}
/* a far piece (COLD2.BIN: the functions no recorded run has called - they are not in the cart, for room): its header
   and its body, to RAM. off: from the store's start; the file starts where the cart's part ends. The cache lines of
   the body's place are thrown away after (whatever way Jo's reader wrote it, the CPU's cache has no old copy). */
int gm_far_read(uint32_t off, uint32_t *hdr, uint32_t n, uint32_t *body)
{
	extern const uint32_t pg_far_at;
	int ok = disc_read("COLD2.BIN", off - (pg_far_at - 0x02400000u), 16, hdr, n, body);
	for (uint32_t a = (uint32_t)body & 0x1ffffff0u, e = ((uint32_t)body & 0x1fffffffu) + n; a < e; a += 16) *(volatile uint32_t *)(0x40000000u | a) = 0;
	gm_far_reads++;
	return ok;
}
void gm_pg_fatal(uint32_t why, uint32_t a)
{
	__asm__ volatile ("mov\t%0,r4\n\tmov\t%1,r5\n\t.word\t0xfffd" : : "r"(why), "r"(a) : "r4", "r5");
	for (;;) { }
}
