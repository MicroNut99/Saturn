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
     PG_DISC(off, d1, n1, d2, n2)  the store's bytes from where it was built (the Saturn: COLD.BIN on the CD) straight
                       into RAM, n1 to d1 and the next n2 to d2, 1 if read - when the store's copy is wrong after its repair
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
#ifndef PG_RDC                                 /* (the first read of a piece may go through the CPU's cache - whole lines at a
                                                  time, the faster way on the Saturn's A-bus; a read made again does not) */
#define PG_RDC(off) PG_RD(off)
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
#ifndef PG_MAP_WORDS
#define PG_MAP_WORDS 320                       /* (the cache by 64 bytes, a bit each: up to 640 KB) */
#endif

struct pg_ven { uint16_t ins[4]; uint32_t target; uint16_t id, age; };
extern struct pg_ven pg_ven[];
extern const uint32_t pg_at[], pg_n, pg_ncart, pg_nres, pg_res_at, pg_far_at;   /* (addresses as linked: the store's own) */
extern const char pg_store[];
void pg_fault(void);
void pg_die(int why, uint32_t a);              /* (the checker's PG_FATAL, sh_stubs.s) */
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
static void rd(uint32_t off, uint32_t n, uint32_t *d, uint32_t *sums, int again)
{
	const volatile uint32_t *s = again ? PG_RD(off) : PG_RDC(off);
	uint32_t s1 = 0, s2 = 0;
	PG_LOCK();
	for (uint32_t i = 0; i < n >> 2; i++) { uint32_t w = s[i]; d[i] = w; s1 += w; s2 += s1; }
	PG_UNLOCK();
	sums[0] = s1; sums[1] = s2;
}
/* a piece's body into d: its header as the tables have it, its sums right - read again twice, then repaired. A far
   piece (not in the store's first part: PG_FAR reads it from where it is kept - the Saturn: a file on the CD) is
   read three times at most */
#ifndef PG_FAR
#define PG_FAR(off, h, n, d) (rd(off, 16, h, far_s, 1), rd((off) + 16, n, d, far_s, 1), 1)
#endif
static void rd_piece(uint32_t id, uint32_t off, uint32_t n, uint32_t *d, uint32_t *nrel)
{
	for (int t = 0; ; t++) {
		uint32_t h[4], hs[2], bs[2];
		if (id >= pg_ncart) {
			uint32_t far_s[2]; (void)far_s;
			if (PG_FAR(off, h, n, d) && h[0] >> 16 == id && h[1] == n) {
				uint32_t s1 = 0, s2 = 0;
				for (uint32_t i = 0; i < n >> 2; i++) { s1 += d[i]; s2 += s1; }
				if (s1 == h[2] && s2 == h[3]) { *nrel = h[0] & 0xffffu; pg_stat.far_id[pg_stat.far++ & 31] = (uint16_t)id; return; }
			}
			if (t < 2) { pg_stat.reread++; continue; }
			PG_FATAL(4, off);
		}
		rd(off, 16, h, hs, t);
		if (h[0] >> 16 == id && h[1] == n) {
			rd(off + 16, n, d, bs, t);
			if (bs[0] == h[2] && bs[1] == h[3]) { *nrel = h[0] & 0xffffu; return; }
		}
		if (t < 2) { pg_stat.reread++; continue; }
		if (t == 2) { pg_stat.repair++; if (PG_REPAIR(off, 16 + n)) continue; }
#ifdef PG_DISC
		/* (docs/45: the store still wrong after the repair - or the repair not read: the piece from the disc straight
		   into RAM, three times at most. The console stopped here once (V24, a piece of the cart wrong after a repair)) */
		for (int k = 0; k < 3; k++) {
			pg_stat.disc++;
			if (PG_DISC(off, h, 16, d, n) && h[0] >> 16 == id && h[1] == n) {
				uint32_t s1 = 0, s2 = 0;
				for (uint32_t i = 0; i < n >> 2; i++) { s1 += d[i]; s2 += s1; }
				if (s1 == h[2] && s2 == h[3]) { *nrel = h[0] & 0xffffu; return; }
			}
		}
#endif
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
#ifndef PG_GAPS
#define PG_GAPS 32
#endif
static struct { uint32_t at, end; } gap[PG_GAPS]; static int ngap;   /* the free room below the end (before blocks that could not move) */
/* the ages: a piece whose veneer went straight to it was used since the last pass - age 0, and its veneer goes to
   pg_fault again (which only marks it); one not used grows older (to 3). pg_tick() is that pass: the embedding
   program calls it now and then (the Saturn: every few seconds), and the collector makes one if none came. */
static int ticked;
void pg_tick(void)
{
	for (uint32_t a = lo; a < bump; a += B_LEN(a)) {
		uint32_t id = B_ID(a); if (id == HOLE) continue;
		struct pg_ven *v = &pg_ven[id];
		if (v->target != FAULT) { v->age = 0; v->target = FAULT; } else if (v->age < 3) v->age++;      /* (never while the pin bits are set) */
	}
	ticked = 1; pg_stat.ticks++;
}
static void gc(uint32_t need, const uint32_t *sp)
{
	pg_stat.gc++;
	/* the stack's words that point into the cache (a map of it by 64 bytes): the blocks there are not moved and not
	   dropped - a word that only looks like an address keeps a block where it is, no more */
	static uint32_t map[PG_MAP_WORDS];
	uint32_t cells = (bump - lo + 63) >> 6;
	for (uint32_t i = 0; i < (cells + 31) >> 5; i++) map[i] = 0;
	for (const uint32_t *p = sp; p < (const uint32_t *)pg_stack_top; p++) { uint32_t v = *p - lo; if (v < bump - lo) map[v >> 11] |= 1u << (v >> 6 & 31); }
	uint32_t by_age[4] = { 0, 0, 0, 0 };
	for (uint32_t a = lo; a < bump; a += B_LEN(a)) {
		uint32_t id = B_ID(a); if (id == HOLE) continue;
		struct pg_ven *v = &pg_ven[id];
		int pin = 0;
		for (uint32_t c = (a - lo) >> 6, e = (a + B_LEN(a) - 1 - lo) >> 6; c <= e && !pin; c++) pin = map[c >> 5] >> (c & 31) & 1;
		if (pin) { v->age |= PIN; pg_stat.pinned += B_LEN(a); } else by_age[v->target != FAULT ? 0 : v->age] += B_LEN(a);
	}
	/* the youngest age that goes: a quarter of the cache free after, or what is needed; if the old ones are not
	   enough, pieces of age 0 too, in the order they came in */
	uint32_t free_now = hi - bump, want = (hi - lo) >> 2; if (want < need) want = need;
	for (int i = 0; i < ngap; i++) free_now += gap[i].end - gap[i].at;
	uint32_t t, got = free_now, extra = 0;
	for (t = 3; t > 0; t--) { got += by_age[t]; if (got >= want) break; }
	if (t == 0) { t = 1; extra = want - got; }
	/* the blocks that stay are moved down, into the room before a block that cannot move if they fit there (the
	   blocks the stack returns into are the last that came in: the room is below them) */
	uint32_t dst = lo, a = lo, end = bump;
	ngap = 0;
	while (a < end) {
		uint32_t n = B_LEN(a), id = B_ID(a);
		if (id != HOLE) {
			struct pg_ven *v = &pg_ven[id];
			uint32_t age = v->target != FAULT ? 0 : v->age & ~PIN;
			if (v->age & PIN) {
				if (dst < a && ngap < PG_GAPS) { gap[ngap].at = dst; gap[ngap].end = a; ngap++; }
				else if (dst < a) put_hole(dst, a);
				dst = a + n; v->age &= ~PIN; pg_stat.pins++;
			} else if (age >= t || (extra && age == 0)) {
				if (age < t) extra = extra > n ? extra - n : 0;
				pg_base[id] = 0; v->target = FAULT; v->age = 0; pg_stat.dropped++;
			} else {
				int direct = v->target != FAULT, g;
				for (g = 0; g < ngap; g++) if (gap[g].end - gap[g].at >= n) break;
				if (g < ngap) { move_block(a, gap[g].at); gap[g].at += n; }
				else { move_block(a, dst); dst += n; }
				if (direct) v->target = pg_base[id];
			}
		}
		a += n;
	}
	bump = dst;
	for (int g = 0; g < ngap; g++) put_hole(gap[g].at, gap[g].end);
	if (!ticked) pg_tick();
	ticked = 0;
}
/* room for a block of n bytes: before a block that could not move, else at the end; 0 none */
static uint32_t room(uint32_t n)
{
	for (int g = 0; g < ngap; g++) if (gap[g].end - gap[g].at >= n) {
		uint32_t a = gap[g].at; gap[g].at += n; put_hole(gap[g].at, gap[g].end); return a;
	}
	if (hi - bump >= n) { uint32_t a = bump; bump += n; return a; }
	return 0;
}

/* ---- a piece called and not in RAM, or in RAM and not called since the cache was last gone through (pg_fault, pg_s.s:
   r1 = the piece, the registers saved on the stack at sp): -> where its code is */
uint32_t pg_load(uint32_t id, const uint32_t *sp)
{
	uint32_t b = pg_base[id];
	if (b) { pg_ven[id].target = b; pg_stat.soft++; return b; }
	uint32_t at = pg_at[id], n = (id + 1 == pg_ncart ? pg_res_at : pg_at[id + 1]) - at - 16, off = at - (uint32_t)pg_store;
	uint32_t blk = room(n + 8), nrel;
	if (!blk) { gc(n + 8, sp); blk = room(n + 8); if (!blk) PG_FATAL(2, n); }
	rd_piece(id, off, n, (uint32_t *)(blk + 8), &nrel);
	uint32_t code = blk + 8, delta = code - (at + 16);
	const uint16_t *r = (const uint16_t *)(code + n - ((2 * nrel + 3) & ~3u));
	for (uint32_t i = 0; i < nrel; i++) *(uint32_t *)(code + r[i]) += delta;
	((uint32_t *)blk)[0] = id << 16 | (n + 8) >> 2; ((uint32_t *)blk)[1] = nrel;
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
		uint32_t ro = pg_res_at - (uint32_t)pg_store + b * 256;
		rd(ro, 248, rblk, s, t);
		uint32_t e[2], es[2]; rd(ro + 248, 8, e, es, t);
		if (s[0] == e[0] && s[1] == e[1]) break;
		if (t < 2) { pg_stat.reread++; continue; }
		if (t == 2) { pg_stat.repair++; if (PG_REPAIR(ro, 256)) continue; }
#ifdef PG_DISC
		{ int ok = 0;                       /* (docs/45: as a piece - the block from the disc into RAM) */
		  for (int k = 0; k < 3 && !ok; k++) {
			pg_stat.disc++;
			if (PG_DISC(ro, rblk, 248, e, 8)) {
				uint32_t s1 = 0, s2 = 0;
				for (uint32_t i = 0; i < 62; i++) { s1 += rblk[i]; s2 += s1; }
				ok = s1 == e[0] && s2 == e[1];
			}
		  }
		  if (ok) break; }
#endif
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
	/* (docs/40: an answer of "none" is kept too, as 1 - no address is odd. Code the translation lacks runs on the
	   core an instruction at a time, and the dispatcher asks here after each: every such question read a block of
	   the table from the store, 256 bytes with their sums - 30,000 blocks in one launch scene, the game at a quarter
	   of its speed for seven seconds) */
	if (rc[c].key == k && rc[c].val) { if (rc[c].val == 1) return 0; val = rc[c].val; }
	else {
		unsigned h = hash_res(k);
		for (;;) {
			int i = PG_HRES[h]; if (i < 0) { rc[c].key = k; rc[c].val = 1; return 0; }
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
