/* pg.c - the translated code that is not always in RAM (R-Type Leo Saturn, docs/35). shgen.py --paged makes each
   function outside the core a piece of a store: 16 bytes of header (its number, how many of its own addresses it
   holds, its length, two sums), the code, the places of those addresses. The store is the Saturn's cartridge RAM,
   where no code runs: a piece is copied into the cache (RAM) the first time it is called - its veneer's jump goes to
   pg_fault (pg_s.s) until then - checked by its sums, its own addresses moved to where it now is. When the cache is
   full the pieces not used since the last time are dropped and the rest moved together; a piece the stack returns
   into stays where it is. The resume entries (a block inside a function: the dispatcher goes on there) are a table
   in the store too, in blocks of 31 with two sums.
   The embedding program gives (pg_conf.h, or -D):
     PG_RD(off)        a pointer to read the store at an offset (the Saturn: the cart past the CPU's cache)
     PG_LOCK / PG_UNLOCK   around every read of the store (the Saturn: the A-bus is one CPU's at a time)
     PG_REPAIR(off, n) the store's bytes are not as built after three reads: put them right (the Saturn: from the
                       CD), 0 if it could not
     PG_FATAL(why, a)  no way on
     PG_HRES           the resume entries' hash, 2^PG_HRES_BITS int16 (the Saturn: VDP2 VRAM), else a static array */
#include <stdint.h>
#ifdef PG_CONF
#include PG_CONF
#endif
#include "pg.h"

#ifndef PG_RD
#define PG_RD(off) ((const volatile uint32_t *)((uint32_t)pg_store + (off)))
#endif
#ifndef PG_LOCK
#define PG_LOCK() ((void)0)
#define PG_UNLOCK() ((void)0)
#endif
#ifndef PG_REPAIR
#define PG_REPAIR(off, n) 0
#endif
#ifndef PG_FATAL
#define PG_FATAL(why, a) do { for (;;) ; } while (0)
#endif
#ifndef PG_HRES_BITS
#define PG_HRES_BITS 15
#endif
#ifndef PG_HRES
static int16_t pg_hres[1 << PG_HRES_BITS];
#define PG_HRES pg_hres
#endif
#ifndef PG_MAX
#define PG_MAX 2048                            /* (pieces: R-Type Leo has 1,959 functions) */
#endif

struct pg_ven { uint16_t ins[4]; uint32_t target; uint16_t id, age; };
extern struct pg_ven pg_ven[];
extern const uint32_t pg_at[], pg_n, pg_nres, pg_res_at;
extern const char pg_store[];
void pg_fault(void);
#define FAULT ((uint32_t)pg_fault)

static uint32_t pg_base[PG_MAX];               /* where a piece's code is now, 0 not in RAM */
static uint32_t lo, hi, bump;                  /* the cache: blocks from lo to bump, free to hi */
uint32_t pg_stack_top;                         /* the stack is searched from the fault up to here */
struct pg_stat pg_stat;

/* a block of the cache: a long (the piece << 16 | its length in longs, this one counted), a long (how many of its
   own addresses), the code, their places (16 bits each, from the code's start); a hole: the piece 0xFFFF, no more */
#define HOLE 0xffffu
#define B_ID(p) (*(uint32_t *)(p) >> 16)
#define B_LEN(p) ((*(uint32_t *)(p) & 0xffffu) << 2)

void pg_init(uint32_t cache_lo, uint32_t cache_hi)
{
	lo = bump = (cache_lo + 3) & ~3u; hi = cache_hi & ~3u;
	for (uint32_t i = 0; i < pg_n; i++) { pg_base[i] = 0; pg_ven[i].target = FAULT; pg_ven[i].age = 0; }
	pg_stat.size = hi - lo;
}

/* ---- reading the store: n bytes (a multiple of 4) at off into d, the two sums of them (s1 the longs' sum, s2 the
   sum of s1 as it grows: a bit changed here and the same bit changed back there do not cancel) */
static void rd(uint32_t off, uint32_t n, uint32_t *d, uint32_t *sums)
{
	const volatile uint32_t *s = PG_RD(off);
	uint32_t s1 = 0, s2 = 0;
	PG_LOCK();
	for (uint32_t i = 0; i < n >> 2; i++) { uint32_t w = s[i]; d[i] = w; s1 += w; s2 += s1; }
	PG_UNLOCK();
	sums[0] = s1; sums[1] = s2;
}
/* a piece's body into d: its header as the tables have it, its sums right - read again twice, then repaired */
static void rd_piece(uint32_t id, uint32_t off, uint32_t n, uint32_t *d, uint32_t *nrel)
{
	for (int t = 0; ; t++) {
		uint32_t h[4], hs[2], bs[2];
		rd(off, 16, h, hs);
		if (h[0] >> 16 == id && h[1] == n) {
			rd(off + 16, n, d, bs);
			if (bs[0] == h[2] && bs[1] == h[3]) { *nrel = h[0] & 0xffffu; return; }
		}
		if (t < 2) { pg_stat.reread++; continue; }
		if (t == 2) { pg_stat.repair++; if (PG_REPAIR(off, 16 + n)) continue; }
		PG_FATAL(1, off);
	}
}

/* ---- the cache full: which pieces the stack returns into (they stay), which were not used since the last time (they
   go, the oldest first, until a quarter of the cache is free - or at least what is needed), the rest moved together */
static void put_hole(uint32_t a, uint32_t e) { while (a < e) { uint32_t n = e - a; if (n > 0x3fffc) n = 0x3fffc; *(uint32_t *)a = HOLE << 16 | n >> 2; a += n; } }
static void move_block(uint32_t from, uint32_t to)
{
	uint32_t n = B_LEN(from), id = B_ID(from), nrel = ((uint32_t *)from)[1];
	if (to != from) {
		uint32_t *s = (uint32_t *)from, *d = (uint32_t *)to;
		for (uint32_t i = 0; i < n >> 2; i++) d[i] = s[i];            /* (to < from: upwards) */
		uint32_t code = to + 8, delta = to - from;
		const uint16_t *r = (const uint16_t *)(to + n - ((2 * nrel + 3) & ~3u));
		for (uint32_t i = 0; i < nrel; i++) *(uint32_t *)(code + r[i]) += delta;
		pg_base[id] = code;
		pg_stat.moved += n;
	}
}
#define PIN 0x8000u
/* the ages: a piece whose veneer went straight to it was used since the last pass - age 0, and its veneer goes to
   pg_fault again (which only marks it); one not used grows older (to 3). pg_tick() is that pass: the embedding
   program calls it now and then (the Saturn: every few seconds), and the collector makes one if none came. */
static int ticked;
void pg_tick(void)
{
	for (uint32_t a = lo; a < bump; a += B_LEN(a)) {
		uint32_t id = B_ID(a); if (id == HOLE) continue;
		struct pg_ven *v = &pg_ven[id];
		if (v->target != FAULT) { v->age = 0; v->target = FAULT; } else if (v->age < 3) v->age++;
	}
	ticked = 1; pg_stat.ticks++;
}
static void gc(uint32_t need, const uint32_t *sp)
{
	pg_stat.gc++;
	/* the stack's words that point into the cache: their blocks are not moved and not dropped */
	uint32_t cand[96]; int nc = 0;
	for (const uint32_t *p = sp; p < (const uint32_t *)pg_stack_top; p++) { uint32_t v = *p; if (v - lo < bump - lo && nc < 96) cand[nc++] = v; }
	uint32_t by_age[4] = { 0, 0, 0, 0 };
	for (uint32_t a = lo; a < bump; a += B_LEN(a)) {
		uint32_t id = B_ID(a); if (id == HOLE) continue;
		struct pg_ven *v = &pg_ven[id];
		int pin = nc >= 96;                                              /* (more than the list holds: nothing moves) */
		for (int i = 0; i < nc && !pin; i++) if (cand[i] - a < B_LEN(a)) pin = 1;
		if (pin) v->age |= PIN; else by_age[v->target != FAULT ? 0 : v->age] += B_LEN(a);
	}
	/* the youngest age that goes: a quarter of the cache free after, or what is needed; if the old ones are not
	   enough, pieces of age 0 too, in the order they came in */
	uint32_t free_now = hi - bump, want = (hi - lo) >> 2; if (want < need) want = need;
	uint32_t t, got = free_now, extra = 0;
	for (t = 3; t > 0; t--) { got += by_age[t]; if (got >= want) break; }
	if (t == 0) { t = 1; extra = want - got; }
	uint32_t dst = lo, a = lo, end = bump;
	while (a < end) {
		uint32_t n = B_LEN(a), id = B_ID(a);
		if (id != HOLE) {
			struct pg_ven *v = &pg_ven[id];
			uint32_t age = v->target != FAULT ? 0 : v->age;
			if (v->age & PIN) {
				put_hole(dst, a); dst = a + n; v->age &= ~PIN; pg_stat.pins++;
			} else if (age >= t || (extra && age == 0)) {
				if (age < t) extra = extra > n ? extra - n : 0;
				pg_base[id] = 0; v->target = FAULT; v->age = 0; pg_stat.dropped++;
			} else {
				int direct = v->target != FAULT;
				move_block(a, dst); if (direct) v->target = pg_base[id];
				dst += n;
			}
		}
		a += n;
	}
	bump = dst;
	if (hi - bump < need) PG_FATAL(2, need);
	if (!ticked) pg_tick();
	ticked = 0;
}

/* ---- a piece called and not in RAM, or in RAM and not called since the cache was last gone through (pg_fault, pg_s.s:
   r1 = the piece, the registers saved on the stack at sp): -> where its code is */
uint32_t pg_load(uint32_t id, const uint32_t *sp)
{
	uint32_t b = pg_base[id];
	if (b) { pg_ven[id].target = b; pg_stat.soft++; return b; }
	uint32_t off = pg_at[id], n = pg_at[id + 1] - off - 16;
	if (hi - bump < n + 8) gc(n + 8, sp);
	uint32_t blk = bump, nrel;
	rd_piece(id, off, n, (uint32_t *)(blk + 8), &nrel);
	uint32_t code = blk + 8, delta = code - ((uint32_t)pg_store + off + 16);
	const uint16_t *r = (const uint16_t *)(code + n - ((2 * nrel + 3) & ~3u));
	for (uint32_t i = 0; i < nrel; i++) *(uint32_t *)(code + r[i]) += delta;
	((uint32_t *)blk)[0] = id << 16 | (n + 8) >> 2; ((uint32_t *)blk)[1] = nrel;
	bump += n + 8;
	pg_base[id] = code; pg_ven[id].target = code; pg_ven[id].age = 0;
	pg_stat.loads++; pg_stat.bytes += n + 16;
	if (bump - lo > pg_stat.high) pg_stat.high = bump - lo;
	return code;
}

/* ---- the resume entries: PS:IP -> where the code goes on (the piece brought in), 0 none. The table's blocks are read
   from the store with their sums; the last answers are kept (the same few places come again and again) */
static unsigned hash_res(uint32_t k) { return (k * 2654435761u) >> (32 - PG_HRES_BITS); }
static uint32_t rblk[64]; static int32_t rblk_no = -1;
static const uint32_t *res_block(uint32_t b)
{
	if ((int32_t)b == rblk_no) return rblk;
	rblk_no = -1;
	for (int t = 0; ; t++) {
		uint32_t s[2];
		rd(pg_res_at + b * 256, 248, rblk, s);
		uint32_t e[2], es[2]; rd(pg_res_at + b * 256 + 248, 8, e, es);
		if (s[0] == e[0] && s[1] == e[1]) break;
		if (t < 2) { pg_stat.reread++; continue; }
		if (t == 2) { pg_stat.repair++; if (PG_REPAIR(pg_res_at + b * 256, 256)) continue; }
		PG_FATAL(3, b);
	}
	rblk_no = (int32_t)b; pg_stat.rblocks++;
	return rblk;
}
void pg_tables(void)
{
	for (int i = 0; i < (1 << PG_HRES_BITS); i++) PG_HRES[i] = -1;
	for (uint32_t i = 0; i < pg_nres; i++) {
		const uint32_t *e = res_block(i / 31) + 2 * (i % 31);
		unsigned h = hash_res(e[0]);
		while (PG_HRES[h] >= 0) h = (h + 1) & ((1 << PG_HRES_BITS) - 1);
		PG_HRES[h] = (int16_t)i;
	}
}
static struct { uint32_t key, val; } rc[256];
uint32_t pg_find_res(uint32_t ps, uint32_t ip)
{
	uint32_t k = ps << 16 | ip, val;
	unsigned c = (k ^ k >> 7 ^ k >> 16) & 255;
	if (rc[c].key == k && rc[c].val) val = rc[c].val;
	else {
		unsigned h = hash_res(k);
		for (;;) {
			int i = PG_HRES[h]; if (i < 0) return 0;
			const uint32_t *e = res_block((uint32_t)i / 31) + 2 * ((uint32_t)i % 31);
			if (e[0] == k) { val = e[1]; break; }
			h = (h + 1) & ((1 << PG_HRES_BITS) - 1);
		}
		rc[c].key = k; rc[c].val = val;
	}
	if (!(val & 0x80000000u)) return val;                              /* a core function's block: its address */
	uint32_t id = val >> 16 & 0x7fff, b = pg_base[id];
	if (!b) b = pg_load(id, (const uint32_t *)__builtin_frame_address(0));
	else if (pg_ven[id].target == FAULT) pg_ven[id].target = b;        /* (used) */
	return b + (val & 0xffffu);
}
