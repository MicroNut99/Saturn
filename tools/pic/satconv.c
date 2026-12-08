/* satconv.c - the M92's picture as VDP1 / VDP2 data (satconv.h, docs/15). */
#include "satconv.h"
/* (no C library on the Saturn's side) */
/* SC_ROW_FRESH(p, n): the caller's: n bytes at p read from memory from here on, not from a cache (docs/27) */
#ifndef SC_ROW_FRESH
#define SC_ROW_FRESH(p, n) do { } while (0)
#endif
/* SC_VERIFY (the Saturn's build, docs/31): a new cell's source is read twice - through the cache and past it, SC_NC(p)
   the caller's address of p past the cache - and the cell is read back from VRAM after it is written; a read or a write
   that does not agree is done again and counted (rderr, wrerr). The console showed one tile cell with bit 15 of its
   words lost for as long as the cell lived. */
/* (docs/39) With the pack's sums (sc_in tsum / ssum: a byte a tile, a byte a sprite - the sum of its bytes, kept where
   reads are not in doubt) a new cell's source is read once, through the cache, and held against its sum; only a read
   that does not agree is made again (past the cache, the cache's lines of it thrown away - SC_PURGE), rderr counted;
   eight reads none right: rdbad, the cell made from the last. The cell is not read back from VRAM (wrerr: 0 in every
   report of the console since V15's VRAM cycle patterns) unless SC_WRCHECK. Two reads and a read back of every new
   cell were most of a new cell's time: a screen of new tiles stood the picture still for 12 frames on the console,
   a scene of new sprites every frame ran at half the pictures. */
static void sc_set(void *d, int v, unsigned long n)
{
	unsigned char *p = d;
	if (!((unsigned long)p & 3)) {                /* (docs/46: by words when it can - 5 % of the layers' time was this, a byte at a time) */
		uint32_t w = (uint32_t)(v & 0xff) * 0x01010101u, *q = (uint32_t *)(void *)p;
		for (; n >= 16; n -= 16, q += 4) { q[0] = w; q[1] = w; q[2] = w; q[3] = w; }
		for (; n >= 4; n -= 4) *q++ = w;
		p = (unsigned char *)q;
	}
	while (n--) *p++ = (unsigned char)v;
}
#ifndef SC_PURGE                     /* (the caller's: the CPU cache's lines of n bytes at p thrown away) */
#define SC_PURGE(p, n) ((void)0)
#endif
/* the sum of n longs' bytes, modulo 256 (n <= 128: each half of acc holds two bytes' sums) */
__attribute__((unused)) static unsigned sc_bsum(const uint32_t *w, int n)
{
	uint32_t acc = 0;
	for (int i = 0; i < n; i++) acc += (w[i] & 0x00ff00ffu) + ((w[i] >> 8) & 0x00ff00ffu);
	return (acc + (acc >> 16)) & 0xffu;
}

/* (a word whose bytes, high first, are to be stored in memory order: as it is on the big-endian SH-2) */
static uint32_t sc_be32(uint32_t v)
{
	const union { uint32_t w; uint8_t b[4]; } t = { 1 };
	return t.b[0] ? (v >> 24 | (v >> 8 & 0xff00) | (v << 8 & 0xff0000) | v << 24) : v;
}
#ifdef SC_PROF                       /* (the Saturn's build: where a frame's time goes, the caller's clock) */
uint32_t sc_prof[8]; uint32_t sc_prof_clock(void);
#endif
/* an entry's two words, code and attribute, as one: on the SH-2 a longword load (the V33's memory keeps each word as a
   big-endian 16-bit value, rt.h) */
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
#define SC_PAIR(p) (*(const uint32_t *)(p))
#else
#define SC_PAIR(p) ((uint32_t)(p)[0] << 16 | (p)[1])
#endif
enum { P_BASE = 2 };                        /* every layer and the sprites; PF2's front dots and PF1's group 2 +1, PF1 group 1's front pens +2 */
enum { V_FULL = 0, V_LOW = 1, V_HIGH = 2, V_NONE = 3 };   /* a tile's cell: all pens, pens 1-7, pens 8-15, none */

/* the caches' table: a tile's (code << 2 | variant) or a sprite's (0x80000000 | code) -> its cell; open addressing,
   a cell's key kept beside it to remove it. 8,192 places for at most 4,096 + 2,048 cells */
#define HT 16384
#define SKEY(code) (0x80000000u | (uint32_t)(code))
/* (the tables' places: the caller's, sc_tables(), else arrays here - the Saturn's build puts them in spare memory) */
#ifndef SC_NO_OWN_TABLES
static uint16_t ht_cell_a[HT];
#else
#define ht_cell_a 0
#endif
/* (docs/40) The table holds cells only - a tile's cell, a sprite's with bit 15, 0xFFFF none; a place's key is its
   cell's (tkey / skey, with the program). 16,384 places for at most 6,143 keys. Up to V20: 8,192 places, their keys
   beside them (in the low work RAM on the Saturn) - three quarters full, and a key taken out went through the run of
   places after it, a hash each: 700-850 cycles a new tile in the model. */
static uint16_t *ht_cell = ht_cell_a;
void sc_tables(uint16_t *cell)
{
	ht_cell = cell ? cell : ht_cell_a;
}
#define HT_NONE 0xffffu
#define HT_KEY(o, v) (((v) & 0x8000u) ? SKEY((o)->skey[(v) & 0x7fffu]) : (o)->tkey[v])
/* (docs/49) Two tables in the one place: the tiles' in its first 8,192, the sprites' in the other 8,192 - the master
   makes the sprites' cells now, the slave the tiles': neither touches the other's half (open addressing in one table
   moved entries of both kinds). At most 4,095 tile cells in 8,192 places, 2,048 sprite cells in 8,192. */
#define HTH (HT / 2)
static inline uint16_t *ht_half(uint32_t k) { return ht_cell + ((k & 0x80000000u) ? HTH : 0); }
static unsigned hsh2(uint32_t k) { return (k * 2654435761u) >> 19; }
static int ht_find(const struct sc_out *o, uint32_t k)
{
	uint16_t *t = ht_half(k); unsigned h = hsh2(k), v;
	while ((v = t[h]) != HT_NONE) { if (HT_KEY(o, v) == k) return (int)(v & 0x7fffu); h = (h + 1) & (HTH - 1); }
	return -1;
}
static void ht_put(uint32_t k, int cell)
{
	uint16_t *t = ht_half(k); unsigned h = hsh2(k);
	while (t[h] != HT_NONE) h = (h + 1) & (HTH - 1);
	t[h] = (uint16_t)((unsigned)cell | ((k & 0x80000000u) ? 0x8000u : 0));
}
/* (the key's cell still holds the key: called before the cell is given its new one) */
static void ht_del(const struct sc_out *o, uint32_t k)
{
	uint16_t *t = ht_half(k); unsigned h = hsh2(k), v;
	for (;;) { v = t[h]; if (v == HT_NONE) return; if (HT_KEY(o, v) == k) break; h = (h + 1) & (HTH - 1); }
	/* (backward-shift deletion: the entries after it that belong before it move up) */
	unsigned j = h;
	for (;;) {
		t[h] = HT_NONE;
		for (;;) {
			j = (j + 1) & (HTH - 1);
			v = t[j];
			if (v == HT_NONE) return;
			unsigned i = hsh2(HT_KEY(o, v));
			if ((h <= j) ? (h < i && i <= j) : (h < i || i <= j)) continue;
			break;
		}
		t[h] = (uint16_t)v; h = j;
	}
}
/* (a code's rank in an RTG2 bitmap: -1 if the pack has it not) */
static uint32_t be32p(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
static int pop32(uint32_t v) { v = v - ((v >> 1) & 0x55555555u); v = (v & 0x33333333u) + ((v >> 2) & 0x33333333u); return (int)((((v + (v >> 4)) & 0x0f0f0f0fu) * 0x01010101u) >> 24); }
static int code_rank(const uint8_t *bm, const uint8_t *rk, int c)
{
	uint32_t w = be32p(bm + 4 * (c >> 5)); int b = 31 - (c & 31);
	if (!((w >> b) & 1)) return -1;
	return (int)(rk[2 * (c >> 5)] << 8 | rk[2 * (c >> 5) + 1]) + (b == 31 ? 0 : pop32(w >> (b + 1)));
}
static unsigned tvict = 1;
/* (docs/39) The tile keys looked up last, a direct table: a screen's names come back to a few hundred tiles, and each
   name made again asks twice - the old entry's cell, the new one's. The hash table's keys are in the low work RAM on the
   Saturn (60 cycles a miss, a probe or more a miss); these 6 KB are with the program. A picture of 3,600 names made
   again stood 12 frames on the console. A cell given to another tile: its key's place here emptied. */
#ifndef SC_TMEMO
#define SC_TMEMO 1024
#endif
/* (docs/46: a key and its cell side by side - one cache line a look, was two: a changed name looks twice) */
static struct { uint32_t k; uint32_t c; } tm[SC_TMEMO];
#define tm_key(i) tm[i].k
#define TM_AT(k) (((k) ^ (k) >> 10) & (SC_TMEMO - 1))
static int tfind(const struct sc_out *o, uint32_t k)
{
	unsigned i = TM_AT(k);
	if (tm[i].k == k) return (int)tm[i].c;
	int c = ht_find(o, k);
	if (c >= 0) { tm[i].k = k; tm[i].c = (uint32_t)c; }
	return c;
}

static int refmode;               /* (the layers keep src[]: tuse[] is a cell's reference count, not its frame) */
/* (SC_NAME_PUT, docs/33: the caller puts a picture's names into VRAM later than its cells - with the picture's registers,
   a frame on. A cell no name uses any more is then still on the screen for two pictures: not taken for a new tile
   until they have passed - a bit a cell for each of the last two pictures) */
#ifdef SC_YIELD_TEST                        /* (a PC test, docs/40: a sprite picture every 37th call from the layers' part) */
#define SC_YIELD(n) do { static int yn_; if (++yn_ % 37 == 0) sc_sprites(o, in, yn_ & 1); } while (0)
#elif defined(SC_YIELD)                     /* (docs/40: sc_layers) */
void SC_YIELD(int nbg);
#else
#define SC_YIELD(n)
#endif
#ifdef SC_NAME_PUT
void SC_NAME_PUT(uint32_t *p, uint32_t v);
static uint32_t quar[2][SC_TCELLS / 32]; static int quar_i;
#define SC_QUAR(c) (((quar[0][(c) >> 5] | quar[1][(c) >> 5]) >> ((c) & 31)) & 1)
#define SC_QUAR_SET(c) (quar[quar_i][(c) >> 5] |= 1u << ((c) & 31))
#else
#define SC_QUAR(c) 0
#define SC_QUAR_SET(c) ((void)0)
#endif
#ifndef SC_BUS_LOCK                 /* (around the reads of the graphics pack; with SC_VERIFY: the cell is taken whole inside) */
#define SC_BUS_LOCK() ((void)0)
#define SC_BUS_UNLOCK() ((void)0)
#else
void gm_abus_lock(void); void gm_abus_unlock(void);
#endif
/* (docs/37) No cell free for a new tile: -1. The caller shows the blank cell and asks again with the next picture - up
   to V17 the name kept the blank cell for good (holes in the picture), and each such tile went through all 4,096 cells
   again (5 ms on the console: a picture of an area's first screen took over 3 s - the stop report). A picture that has
   found no cell once finds none later (the cells let go in it are not free before two pictures have passed): one
   search a picture. */
static uint16_t tfull_at, sfull_at;
static int purge_all;            /* (the picture before found no cell: every unseen entry let go - below) */
/* (what a row was last let go for - not shown: 0; shown whole: 0x40; shown from column c: 0x80 | c - and 0xFF once an
   entry of it is written: a row whose turn comes and that is as it was then is not gone through again. Going through
   a row is 256 bytes of the low work RAM: 18,000 cycles a picture for the eight rows, a tenth of the conversion.) */
static uint8_t pclean[4][SC_MAPS][64];
/* (docs/40) The unseen entries are let go only when the cells are wanted: the tile cells some name holds counted
   (tused) - over half of them: the rows no line shows and the maps no part uses; over five eighths: a shown row's
   entries outside its columns too. V18-V20 let them go always, a row a picture: where the game jumps its scroll back
   over tiles it has shown (area 3's demo, 423 frames in: both playfields 174 pixels, the picture the same) every
   name and 417 cells were made again - the picture stood 8-12 frames on the console. */
static int tused;
#ifndef SC_PURGE_ROWS
#define SC_PURGE_ROWS (SC_TCELLS / 2)
#define SC_PURGE_COLS (SC_TCELLS * 5 / 8)
#endif
static int __attribute__((noinline)) tile_cell_slow(struct sc_out *o, const struct sc_in *in, int code, int var)
{
	if (var == V_NONE) return 0;
	uint32_t k = (uint32_t)code << 2 | (uint32_t)var;
	int c = tfind(o, k);
	if (c >= 0) { if (refmode) { if (!o->tuse[c]++) tused++; } else o->tuse[c] = o->frame; return c; }
	if (tfull_at == o->frame) { o->tmiss_full++; return -1; }
#ifdef SC_DBGT
	uint32_t dt0 = sc_prof_clock();
#endif
	/* a cell not used this frame - or, counting references, used by no name (cell 0: blank, kept) */
	int tries = 0;
	while (refmode ? (o->tuse[tvict] != 0 || SC_QUAR(tvict)) : o->tuse[tvict] == o->frame) { tvict = tvict + 1 < SC_TCELLS ? tvict + 1 : 1; if (++tries >= SC_TCELLS) { o->tmiss_full++; tfull_at = o->frame; return -1; } }
	c = (int)tvict; tvict = tvict + 1 < SC_TCELLS ? tvict + 1 : 1;
	if (o->tkey[c] != 0xffffffffu) { uint32_t ok = o->tkey[c]; ht_del(o, ok); if (tm[TM_AT(ok)].k == ok) tm[TM_AT(ok)].k = 0xffffffffu; }
#ifdef SC_DBGT
	uint32_t dt1 = sc_prof_clock();
#endif
	static const uint32_t blankw[32];
	const uint8_t *const blank = (const uint8_t *)blankw;
	const uint8_t *src; int r = -1;
	SC_BUS_LOCK();                 /* (the Saturn: the pack is in the cart - its reads with the A-bus lock held, docs/35) */
	if (in->tbm) {
		r = code_rank(in->tbm, in->trk, code);         /* (the index is in VRAM since docs/37: read once) */
		src = r < 0 ? blank : in->tiles + (unsigned long)r * 32;
	}
	else src = !in->tidx ? in->tiles + (unsigned long)code * 32 : in->tidx[code] ? in->tiles + (unsigned long)(in->tidx[code] - 1) * 32 : blank;
#ifdef SC_VERIFY
	uint32_t raw[8];
	{ const uint32_t *ca = (const uint32_t *)src; const volatile uint32_t *nc = (const volatile uint32_t *)SC_NC(src);
	  if (in->tsum && r >= 0) {
		unsigned want = in->tsum[r];
		for (int i = 0; i < 8; i++) raw[i] = ca[i];
		for (int tries = 0; sc_bsum(raw, 8) != want; tries++) {
			o->rderr++;
			if (tries >= 7) { o->rdbad++; break; }
			SC_PURGE(src, 32);
			for (int i = 0; i < 8; i++) raw[i] = nc[i];
		}
	  } else {
		int tries = 0, bad;
		do {
			bad = 0;
			for (int i = 0; i < 8; i++) raw[i] = nc[i];
			for (int i = 0; i < 8; i++) if (raw[i] != (tries ? nc[i] : ca[i])) bad = 1;
			if (bad) o->rderr++;
		} while (bad && ++tries < 8);
	  }
	  src = (const uint8_t *)raw; }
	SC_BUS_UNLOCK();
#endif
#ifdef SC_DBGT
	uint32_t dt2 = sc_prof_clock();
#endif
	/* (the variants by longs: a pen is a nibble - its high bit in m, every bit of a front pen's nibble in m * 15) */
	uint32_t tw[8];
	{ const uint32_t *sw = (const uint32_t *)src;      /* (the packs are 4-byte aligned) */
	  if (var == V_LOW) for (int i = 0; i < 8; i++) { uint32_t w = sw[i], m = (w >> 3) & 0x11111111u; tw[i] = w & ~(m * 15u); }
	  else if (var == V_HIGH) for (int i = 0; i < 8; i++) { uint32_t w = sw[i], m = (w >> 3) & 0x11111111u; tw[i] = w & (m * 15u); }
	  else for (int i = 0; i < 8; i++) tw[i] = sw[i]; }
	volatile uint32_t *d = (volatile uint32_t *)(o->tcell + (unsigned long)c * 32);
	for (int i = 0; i < 8; i++) d[i] = tw[i];
#if defined(SC_VERIFY) && defined(SC_WRCHECK)
	for (int tries = 0; tries < 4; tries++) {
		int bad = 0;
		for (int i = 0; i < 8; i++) if (d[i] != tw[i]) { bad = 1; d[i] = tw[i]; }
		if (!bad) break;
		o->wrerr++;
	}
#endif
#ifdef SC_DBGT
	uint32_t dt3 = sc_prof_clock();
#endif
	o->tkey[c] = k; o->tuse[c] = refmode ? 1 : o->frame; ht_put(k, c); o->tnew++;
#ifdef SC_DBGT
	{ uint32_t dt4 = sc_prof_clock(); o->dbgt[0] += (uint16_t)(dt1 - dt0); o->dbgt[1] += (uint16_t)(dt2 - dt1); o->dbgt[2] += (uint16_t)(dt3 - dt2); o->dbgt[3] += (uint16_t)(dt4 - dt3); }
#endif
	if (refmode) tused++;
	tm[TM_AT(k)].k = k; tm[TM_AT(k)].c = (uint32_t)c;
	return c;
}

/* the sprite cache: a direct table (32,768 codes) -> cell */
static unsigned svict;
#define SC_MEMO 1024
static uint16_t memo_code[SC_MEMO], memo_cell[SC_MEMO];
/* (a packed sprite cell, pack_game.py's: four quarters, each a mask word - a bit a byte kept, high first - and its bytes) */
static void spr_unpack(const uint32_t *z, uint32_t *out)
{
	for (int q = 0; q < 4; q++) {
		const uint8_t *zb = (const uint8_t *)z++;
		uint32_t mk = (uint32_t)zb[0] << 24 | (uint32_t)zb[1] << 16 | (uint32_t)zb[2] << 8 | zb[3];   /* (big-endian) */
		const uint8_t *b = (const uint8_t *)z; int n = 0;
		for (int w = 0; w < 8; w++) {          /* (four bytes of the cell at a time: none kept, all kept, else one by one) */
			unsigned nib = mk >> 28; uint32_t v;
			mk <<= 4;
			if (!nib) v = 0;
			else if (nib == 15) { v = (uint32_t)b[n] << 24 | (uint32_t)b[n + 1] << 16 | (uint32_t)b[n + 2] << 8 | b[n + 3]; n += 4; }
			else { v = 0; if (nib & 8) v = (uint32_t)b[n++] << 24; if (nib & 4) v |= (uint32_t)b[n++] << 16; if (nib & 2) v |= (uint32_t)b[n++] << 8; if (nib & 1) v |= b[n++]; }
			out[8 * q + w] = sc_be32(v);
		}
		z += (n + 3) >> 2;
	}
}
/* (docs/42: the block counts each row was last seen with, and a row's columns to go through) */
static uint32_t vbs[4][SC_MAPS][64][2];
static uint32_t vrr_pic;                    /* (docs/44: pictures, for the row read anyway) */
/* (docs/40: the sprites' own picture count - a sprite picture can be made while a layer pass runs, sc_sprites) */
static uint16_t sfr = 1;
__attribute__((noinline)) static int spr_cell(struct sc_out *o, const struct sc_in *in, int code)
{
	int c = ht_find(o, SKEY(code));
	if (c >= 0) { o->suse[c] = sfr; return c; }
	if (sfull_at == sfr) { o->smiss_full++; return -1; }
	int tries = 0;
	/* (docs/33: not a cell of this picture's nor of the one before - VDP1 is still drawing that one from its list while
	   this one is converted: a cell taken from it showed the new sprite's graphics in the old sprite's place for a frame) */
	while (o->suse[svict] == sfr || (o->suse[svict] && o->suse[svict] == (uint16_t)(sfr - 1))) { svict = (svict + 1) % SC_SCELLS; if (++tries >= SC_SCELLS) { o->smiss_full++; sfull_at = sfr; return -1; } }
	c = (int)svict; svict = (svict + 1) % SC_SCELLS;
	if (o->skey[c] != 0xffffffffu) ht_del(o, SKEY(o->skey[c]));
	static const uint32_t blank[32];
	long zoff = -1; int sk = -1;
	SC_BUS_LOCK();
	if (in->sbm) { int r = code_rank(in->sbm, in->srk, code);          /* (the index is in VRAM: read once) */
		if (r >= 0) { sk = in->smap[2 * r] << 8 | in->smap[2 * r + 1]; zoff = (long)be32p(in->soff2 + 4 * sk); } }
	else if (in->soff && in->sidx && in->sidx[code]) zoff = (long)in->soff[in->sidx[code] - 1];
	uint32_t buf[32];
	if (zoff >= 0) {
		const uint32_t *z = (const uint32_t *)(in->sprs_over && zoff >= in->sprs_cut ? in->sprs_over + (zoff - in->sprs_cut) : in->sprs + zoff);
		spr_unpack(z, buf);
#ifdef SC_VERIFY
		if (in->ssum && sk >= 0) {
			unsigned want = in->ssum[sk];
			for (int tries = 0; sc_bsum(buf, 32) != want; tries++) {
				o->rderr++;
				if (tries >= 7) { o->rdbad++; break; }
				SC_PURGE(z, 160);                              /* (a packed cell is 144 bytes at most) */
				spr_unpack((const uint32_t *)SC_NC(z), buf);
			}
		} else {
			uint32_t chk[32]; int tries = 0, bad;
			do {
				bad = 0;
				spr_unpack((const uint32_t *)SC_NC(z), chk);
				for (int i = 0; i < 32; i++) if (chk[i] != buf[i]) { bad = 1; buf[i] = chk[i]; }
				if (bad) o->rderr++;
			} while (bad && ++tries < 8);
		}
#endif
	} else {
		const uint8_t *src = in->sbm || (in->soff && in->sidx) ? (const uint8_t *)blank : !in->sidx ? in->sprs + (unsigned long)code * 128 : in->sidx[code] ? in->sprs + (unsigned long)(in->sidx[code] - 1) * 128 : (const uint8_t *)blank;
		for (int i = 0; i < 32; i++) buf[i] = ((const uint32_t *)src)[i];   /* (the packs are 4-byte aligned) */
	}
	SC_BUS_UNLOCK();
	{ volatile uint32_t *d = (volatile uint32_t *)(o->scell + (unsigned long)c * 128);
	  for (int i = 0; i < 32; i++) d[i] = buf[i];
#if defined(SC_VERIFY) && defined(SC_WRCHECK)
	  for (int tries = 0; tries < 4; tries++) {
		int bad = 0;
		for (int i = 0; i < 32; i++) if (d[i] != buf[i]) { bad = 1; d[i] = buf[i]; }
		if (!bad) break;
		o->wrerr++;
	  }
#endif
	}
	o->skey[c] = (uint32_t)code; o->suse[c] = sfr; ht_put(SKEY(code), c); o->snew++;
	return c;
}

void sc_init(struct sc_out *o)
{
	uint8_t *tc = o->tcell, *scl = o->scell; uint32_t *nm[4][SC_MAPS], *sr[4][SC_MAPS];
	for (int n = 0; n < 4; n++) for (int m = 0; m < SC_MAPS; m++) { nm[n][m] = o->nbg[n].name[m]; sr[n][m] = o->nbg[n].src[m]; }
	sc_set(o, 0, sizeof *o);
	o->tcell = tc; o->scell = scl;
	for (int n = 0; n < 4; n++) for (int m = 0; m < SC_MAPS; m++) { o->nbg[n].name[m] = nm[n][m]; o->nbg[n].src[m] = sr[n][m]; }
	refmode = o->nbg[0].src[0] != 0;
	for (int n = 0; n < 4; n++) for (int m = 0; m < SC_MAPS; m++) if (o->nbg[n].src[m]) for (int i = 0; i < 64 * 64; i++) o->nbg[n].src[m][i] = 0xffffffffu;
	/* (the blank cell 0) */
	if (tc) for (int i = 0; i < 8; i++) ((volatile uint32_t *)tc)[i] = 0;
	for (int i = 0; i < HT; i++) ht_cell[i] = HT_NONE;
	for (int i = 0; i < SC_TMEMO; i++) tm[i].k = 0xffffffffu;
	tused = 0;
	for (int i = 0; i < SC_TCELLS; i++) { o->tkey[i] = 0xffffffffu; o->tuse[i] = 0; }
	for (int i = 0; i < SC_SCELLS; i++) { o->skey[i] = 0xffffffffu; o->suse[i] = 0; }
	tvict = 1; svict = 0; tfull_at = sfull_at = 0; purge_all = 0;
	sc_set(pclean, 0xff, sizeof pclean);
	for (int i = 0; i < SC_MEMO; i++) memo_code[i] = 0xffff;
	o->frame = 1; sfr = 1;
}

/* which NBG shows which playfield, and how a tile's priority group picks its cell there.
   docs/31: PF1's group 2 tiles (all pens in front of the sprites: the status bar is made of them) are on NBG0 with
   VDP2's special priority bit, per character - a priority number up, as PF2's front dots. They were on NBG2, whose split
   at the status bar is a register write at a timer interrupt (only NBG0 and NBG1 have a line scroll table); the
   console at times made it a line late - the bar a line down. NBG2 keeps group 1's pens 8-15 alone. */
static const int nbg_pf[4] = { 0, 1, 0, 2 };           /* NBG0 PF1, NBG1 PF2, NBG2 PF1 group 1's front pens, NBG3 PF3 */
static int variant(int nbg, int grp)
{
	switch (nbg) {
	case 0: return grp == 1 ? V_LOW : V_FULL;                         /* PF1: group 1's pens 1-7; groups 0 and 2 whole */
	case 2: return grp == 1 ? V_HIGH : V_NONE;                        /* PF1 group 1's pens 8-15 */
	default: return V_FULL;                                           /* PF2 (group 1: the special bit), PF3 */
	}
}

static int vgen_off;               /* (the master's write counts found wrong once: not used again - docs/27) */
/* (docs/33) PF2's tiles in front of the sprites. Group 1 - pens 8-15 in front - is NBG1's special priority by the dot
   (the function code: pens 8-15). Group 2 - all pens in front - is the title's: the logo's shine, PF2 over the logo's
   sprites; VDP2 has one function code a screen, so a picture whose PF2 rows hold group 2 and no group 1 is shown with
   NBG1's special priority by the character (sc_layer.special 1, the register's - SFPRMD - with the picture), any other
   by the dot as before. A row's count of each group is kept as its names are made. */
static uint8_t pf2_grp[2][SC_MAPS][64];
static int variant(int nbg, int grp);
/* (docs/46) A tile's cell when the table of the last keys has it - the usual case - without a call; the rest as before */
static inline __attribute__((always_inline)) int tile_cell(struct sc_out *o, const struct sc_in *in, int code, int var)
{
	if (var != V_NONE) {
		uint32_t k = (uint32_t)code << 2 | (uint32_t)var; unsigned i = TM_AT(k);
		if (tm[i].k == k) { int c = (int)tm[i].c; if (refmode) { if (!o->tuse[c]++) tused++; } else o->tuse[c] = o->frame; return c; }
	}
	return tile_cell_slow(o, in, code, var);
}
static inline __attribute__((always_inline)) int tfind_q(const struct sc_out *o, uint32_t k)
{
	unsigned i = TM_AT(k);
	if (tm[i].k == k) return (int)tm[i].c;
	return tfind(o, k);
}
/* a name's entry let go: its cell one reference less (none left: free once two pictures have passed) */
static inline __attribute__((always_inline)) void name_drop(struct sc_out *o, int nbg, int m, int r, uint32_t old)
{
	uint16_t oa = (uint16_t)old;
	if (nbg == 1 && (oa & 0x180)) pf2_grp[(oa & 0x100) ? 1 : 0][m][r]--;
	int ov = variant(nbg, (oa & 0x100) ? 2 : (oa & 0x80) ? 1 : 0);
	if (ov != V_NONE) { int oc = tfind_q(o, (uint32_t)((((old >> 16) + ((oa & 0x8000) << 1)) & 0xffff) << 2 | ov)); if (oc > 0 && o->tuse[oc]) { if (!--o->tuse[oc]) { tused--; SC_QUAR_SET(oc); } } }
}
#ifdef SC_LPROF
extern uint32_t sc_lprof3[4][4];
#endif
/* (docs/46) A row's entries: what layer() hands on - see there */
struct rx { struct sc_out *o; const struct sc_in *in; struct sc_layer *ly; int nbg, m, r; uint32_t *srow; int vchk; int vrow; const volatile uint32_t *vgen; };
/* an entry's name made (its cell, the name word, put) */
static inline __attribute__((always_inline)) void name_make(struct rx *x, int c, uint32_t key)
{
	uint16_t attr = (uint16_t)key;
	int code = (int)(((key >> 16) + ((attr & 0x8000) << 1)) & 0xffff);
	int grp = (attr & 0x100) ? 2 : (attr & 0x80) ? 1 : 0;
	int nbg = x->nbg;
	int cell = tile_cell(x->o, x->in, code, variant(nbg, grp));
	uint32_t nm;
	if (cell < 0) {         /* (no cell free: the blank one, and the entry asked again with the next picture - docs/37) */
		nm = 0;
		if (x->srow) { x->srow[c] = 0xffffffffu; x->ly->sig[x->m][x->r][0] = 0; }
	} else {
		nm = (uint32_t)cell | (uint32_t)(attr & 0x3f) << 16;
		if (attr & 0x200) nm |= 1u << 30;
		if (attr & 0x400) nm |= 1u << 31;
		if (nbg == 1 && grp) { nm |= 1u << 29; pf2_grp[grp - 1][x->m][x->r]++; }
		if (nbg == 0 && grp == 2) nm |= 1u << 29;   /* (PF1's group 2: the whole character a priority up - docs/31) */
	}
#ifdef SC_NAME_PUT
	SC_NAME_PUT(&x->ly->name[x->m][x->r * 64 + c], nm);
#else
	x->ly->name[x->m][x->r * 64 + c] = nm;
#endif
}
/* an entry not as it was: the old name's cell let go, the new one made */
static void __attribute__((noinline)) row_chg(struct rx *x, int c, uint32_t key)
{
	struct sc_out *o = x->o; const struct sc_in *in = x->in; (void)in;
	if (x->vchk) {
		/* (changed, the count not: a missed write, or the master between its write and its count - that comes within a
		   few instructions; waited for a while before it is taken as missed) */
		const volatile uint32_t *gp = &x->vgen[x->vrow]; int t = 20000;   /* (~120 k cycles at most: a master interrupt can fall between the two) */
		while (t && *gp + *in->vall == x->ly->sig[x->m][x->r][1]) t--;
		if (!t && !o->vbad++) o->vbad_row = x->vrow;
		x->vchk = 0;
	}
#ifdef SC_DBGCNT
	o->dbg[3]++;
#endif
	{ static uint8_t yc; if (!(++yc & 7)) SC_YIELD(x->nbg); }   /* (docs/40: the caller's look at the clock - docs/46: every 8th name made again, ~2 k cycles) */
#ifdef SC_LPROF
	uint32_t lt = sc_prof_clock(), ln = o->tnew; sc_lprof3[x->nbg][0]++;
#endif
	uint32_t old = x->srow[c];
	x->srow[c] = key; pclean[x->nbg][x->m][x->r] = 0xff;
	if (old != 0xffffffffu) name_drop(o, x->nbg, x->m, x->r, old);
	name_make(x, c, key);
#ifdef SC_LPROF
	sc_lprof3[x->nbg][1] += (uint32_t)(o->tnew - ln); sc_lprof3[x->nbg][2] += (uint16_t)(sc_prof_clock() - lt);
#endif
}
/* the entries gone through: the listed columns (ng >= 0), or i0..i1 from column c */
static void __attribute__((noinline)) row_scan(struct rx *x, const uint16_t *row, const uint8_t *gl, int ng, int i0, int i1, int c)
{
	const uint32_t *srow = x->srow;
	if (ng >= 0) {
		for (int i = 0; i < ng; i++) { int cc = gl[i]; uint32_t key = SC_PAIR(row + 2 * cc); if (srow[cc] != key) row_chg(x, cc, key); }
	} else
		for (int i = i0; i < i1; i++, c = (c + 1) & 63) { uint32_t key = SC_PAIR(row + 2 * c); if (srow[c] != key) row_chg(x, c, key); }
}
/* (docs/37) The entries a picture does not show - a row no line shows, the columns outside the 41 its lines start at,
   a map no part uses - kept their cells for as long as the game left them alone: over a few minutes every one of the
   4,095 cells was held by names nobody saw, and a new tile found none. They are let go: a row a layer a picture, in
   turn (every row, in the picture after one that found no cell); a row let go is made again when it is next shown. */
#ifdef SC_LPROF                        /* (a test, docs/44: a layer's time by phase - the lines, the names, the purge; summed) */
uint32_t sc_lprof[4][4];
uint32_t sc_lprof3[4][4];              /* (docs/45: entries changed, new tile cells, ticks making changed entries' names) */
uint32_t sc_lprof2[4][4];              /* (rows needed, rows gone through, entries gone through, ticks in those rows) */
#define LPR_SKIP do { } while (0)
#define LPT(k) do { uint32_t t_ = sc_prof_clock(); sc_lprof[nbg][k] += (uint16_t)(t_ - lp_t); lp_t = t_; } while (0)
#else
#define LPT(k) do { } while (0)
#define LPR_SKIP do { } while (0)
#endif
static void layer(struct sc_out *o, const struct sc_in *in, int nbg)
{
#ifdef SC_LPROF
	uint32_t lp_t = sc_prof_clock(); sc_lprof[nbg][3]++;
#endif
	struct sc_layer *ly = &o->nbg[nbg];
	int L = nbg_pf[nbg];
	ly->prio = (uint8_t)(nbg == 2 ? P_BASE + 2 : P_BASE);
	ly->special = (uint8_t)(nbg == 1 ? 2 : nbg == 0 ? 1 : 0); ly->opaque = nbg == 3;
	/* (docs/40) A map keeps the base it holds. Up to V20 the maps were given out anew each picture, in the order the
	   picture's parts named their bases: a part more or less, or two parts the other way round, and a base's names
	   were all made again in the other map - area 3's demo, 423 frames in: PF1's 2,460 names for nothing, the picture
	   still for 8-12 frames on the console. The bases this picture shows first; one that has no map takes a map
	   that never held a base, else one this picture does not show. */
	uint8_t lv[SC_MAPS]; for (int m = 0; m < SC_MAPS; m++) lv[m] = 0;
	{ uint8_t want[4] = { 0, 0, 0, 0 };
	  for (int s = 0; s < in->nseg; s++) { uint16_t mc = in->seg[s].ports[12 + L]; if (!(mc & 0x10)) want[mc & 3] = 1; }
	  for (int m = 0; m < SC_MAPS; m++) if (ly->bound[m] && want[ly->base[m]]) { lv[m] = 1; want[ly->base[m]] = 0; }
	  for (int b = 0; b < 4; b++) if (want[b]) {
		int m;
		for (m = 0; m < SC_MAPS; m++) if (!ly->bound[m]) break;
		if (m == SC_MAPS) for (m = 0; m < SC_MAPS; m++) if (!lv[m]) break;
		if (m == SC_MAPS) continue;                    /* (more bases than maps: the part is left out below, warn 2) */
		ly->base[m] = (uint8_t)b; ly->bound[m] = 1; lv[m] = 1;
	  } }
	ly->nmap = 0; for (int m = 0; m < SC_MAPS; m++) ly->nmap += lv[m];
	/* (docs/44) The lines: up to V23 all 224 of line[] were cleared and written again for every layer in every
	   picture - 14 k cycles a layer in the console model, a fifth of a picture in the ruins (the SH-2's cache writes
	   through: each store is a write to memory). With SC_LAZY_LINES only the raster parts are kept (lpart: first
	   line, last line, map, X, Y at the first line - at most 8, one a part of the frame) and line[] is written only
	   where the parts cannot say it: rowscroll (a line's X of its own - the title's logo) or parts that overlap or
	   come out of line order. lfill says which; sc_fill_lines() makes line[] from the parts for a reader that wants
	   it (m92ref on the PC). */
	int eager = 1;
#ifdef SC_LAZY_LINES
	{ int lastk1 = -1; eager = 0;
	  for (int s = 0; s < in->nseg; s++) {
		uint16_t mc = in->seg[s].ports[12 + L];
		if (mc & 0x10) continue;
		if ((mc & 0x40) && nbg < 2) eager = 1;
		int k0 = in->seg[s].y0 - 8, k1 = in->seg[s].y1 - 8;
		if (k0 < 0) k0 = 0;
		if (k1 > SC_LINES - 1) k1 = SC_LINES - 1;
		if (k0 > k1) continue;
		if (k0 <= lastk1) eager = 1;
		lastk1 = k1;
	  } }
#endif
	ly->lfill = (uint8_t)eager;
	if (eager) for (int k = 0; k < SC_LINES; k++) ly->line[k].on = 0;
	/* the rows of each map the lines show (to build only those) */
	uint8_t need[SC_MAPS][64]; sc_set(need, 0, sizeof need);
	int xm[SC_MAPS]; for (int m = 0; m < SC_MAPS; m++) xm[m] = -1;
	int rtop[SC_MAPS]; for (int m = 0; m < SC_MAPS; m++) rtop[m] = -1;   /* (a map's row at the top of what the picture shows of it) */
	ly->non = 0;
	int16_t cur[8][5]; int np = 0, rowsany = 0;     /* (the parts that set the lines: the same as last time - the lines are; docs/28) */
	for (int s = 0; s < in->nseg; s++) {
		const struct sc_seg *sg = &in->seg[s];
		uint16_t mc = sg->ports[12 + L];
		if (mc & 0x10) continue;                      /* (disabled) */
		/* (docs/33: rowscroll - the control's bit 6: each line's X from the table in VRAM at F400 + 400h x the playfield,
		   indexed by the line of the map, m92_v.cpp - is the title's: PF2, the logo's shine. NBG0 and NBG1 have a line
		   scroll table: each line's X goes there. Not on NBG2 / NBG3, and the wide maps, bit 2: not seen in the game.) */
		int rows = (mc & 0x40) && nbg < 2;
		if ((mc & 0x04) || ((mc & 0x40) && !rows)) o->warn |= 1;
		const uint16_t *rs = L < 2 && in->rs[L] ? in->rs[L] : in->vram + (0xf400 + 0x400 * L) / 2;
		int base = mc & 3, m;
		for (m = 0; m < SC_MAPS; m++) if (lv[m] && ly->base[m] == base) break;
		if (m == SC_MAPS) { o->warn |= 2; continue; }
		int scrolly = sg->ports[4 * L], scrollx = sg->ports[4 * L + 2];
		/* (a part's lines at once: X the same on each, Y one more a line; the rows it shows marked by row, not by line;
		   the column the lines start at kept for the names below - docs/24) */
		int k0 = sg->y0 - 8, k1 = sg->y1 - 8;
		if (k0 < 0) k0 = 0;
		if (k1 > SC_LINES - 1) k1 = SC_LINES - 1;
		if (k0 > k1) continue;
		int x = (80 - 2 * L + scrollx) & 511, y = (k0 + 8 + 128 + scrolly) & 511, y0 = y;
		if (np < 8) { int16_t *q = cur[np++]; q[0] = (int16_t)k0; q[1] = (int16_t)k1; q[2] = (int16_t)m; q[3] = (int16_t)x; q[4] = (int16_t)y; }
		else np = 9;
		if (eager) for (struct sc_line *ln = &ly->line[k0], *le = &ly->line[k1]; ln <= le; ln++) {
			ly->non += !ln->on; ln->on = 1; ln->map = (uint8_t)m; ln->x = (int16_t)(rows ? (80 - 2 * L + rs[y]) & 511 : x); ln->y = (int16_t)y;
			y = (y + 1) & 511;
		} else ly->non += k1 - k0 + 1;              /* (the parts in order, none over another: a line is in one part) */
		if (rows) rowsany = 1;                        /* (the lines not as their parts say: written every picture) */
		for (int r = 0, nr = ((y0 & 7) + (k1 - k0 + 1) + 7) >> 3; r < nr; r++) need[m][((y0 >> 3) + r) & 63] = 1;
		if (rtop[m] < 0) rtop[m] = (y0 >> 3) & 63;
		int c0 = x >> 3;
		xm[m] = rows ? 64 : xm[m] == -1 ? c0 : xm[m] == c0 ? c0 : 64;   /* (rowscroll: all of a row's columns) */
	}
	{ int same = np <= 8 && np == ly->lnp; for (int i = 0; i < np && same; i++) for (int j = 0; j < 5 && same; j++) same = cur[i][j] == ly->lpart[i][j];
	  ly->lchg = !same || rowsany; ly->lnp = np; for (int i = 0; i < np && i < 8; i++) for (int j = 0; j < 5; j++) ly->lpart[i][j] = cur[i][j]; }
	const volatile uint32_t *vgen = in->vgen && !vgen_off ? in->vgen : 0;
	/* (the row read anyway this time - docs/44: one layer's a picture, in turn; up to V23 each layer's every picture,
	   ~3 k cycles each in the console model. A missed write is found within 256 pictures, not 64) */
	static uint8_t vrr_a[4]; int vrr = -1;
	if ((vrr_pic & 3) == nbg) vrr = vrr_a[nbg] = (uint8_t)((vrr_a[nbg] + 1) & 63);
	LPT(0);
	/* the names: only the rows shown, only the 41 columns from the lines' left edge (all 64 if their X differ) */
	for (int m = 0; m < SC_MAPS; m++) {
		if (!lv[m]) continue;
		int base = ly->base[m] * 0x2000;
		int c0 = xm[m] < 0 || xm[m] >= 64 ? 0 : xm[m], nc = xm[m] < 0 || xm[m] >= 64 ? 64 : 41;
		uint32_t tag = 0x80000000u | (uint32_t)ly->base[m] << 8 | (uint32_t)(nc == 64 ? 64 : c0);
		/* (docs/40: the rows from the top of the screen down - the names go to the caller in the order the raster meets
		   them: a whole screen of names is not written in one blank, main.c nl_flush) */
		/* (docs/44: the rows to visit, picked first in a tight loop - a row the counts say is as it was, at the same
		   columns, is not this picture's re-read row: not visited. Up to V23 each needed row came into the loop below,
		   ~300 cycles in the console model before it was let go; ~27 of a layer's 30 in the ruins) */
		uint8_t vis[64]; int nvis = 0;
		{ int rt = rtop[m] < 0 ? 0 : rtop[m];
		  if (refmode && vgen) {
			uint32_t va = *in->vall; const volatile uint32_t *vg = vgen + (base >> 7);
			for (int rr = 0; rr < 64; rr++) {
				int r = (rt + rr) & 63;
				if (!need[m][r]) continue;
				const uint32_t *sg = ly->sig[m][r];
#ifndef SC_VGEN_CHECKALL
				if (sg[0] == tag && sg[1] == vg[r] + va && r != vrr) continue;
#endif
				vis[nvis++] = (uint8_t)r;
			}
		  } else for (int rr = 0; rr < 64; rr++) { int r = (rt + rr) & 63; if (need[m][r]) vis[nvis++] = (uint8_t)r; } }
		for (int iv = 0; iv < nvis; iv++) {
			int r = vis[iv];
#ifdef SC_LPROF
			sc_lprof2[nbg][0]++; uint32_t lr_t = sc_prof_clock();
#endif
			const uint16_t *row = in->vram + ((base + 128 * r) & 0x7fff);   /* (a row's 64 entries: code, attribute) */
#ifdef SC_DBGB
			uint32_t b0 = sc_prof_clock(), b1 = b0;
#define SC_DBGB_END o->dbgt[0] += (uint16_t)(b1 - b0), o->dbgt[1] += (uint16_t)(sc_prof_clock() - b1), o->dbgt[2]++
#endif
			uint32_t *srow = refmode ? ly->src[m] + r * 64 : 0;
			int vchk = 0;
			int pi0 = 0, pi1 = nc;              /* (the columns gone through, of the nc from c0: all of them, or - below - the new ones) */
			int ng = -1; uint8_t gl[80];        /* (docs/42: or the columns listed in gl[]) */
			if (nbg == 1 && !srow) pf2_grp[0][m][r] = pf2_grp[1][m][r] = 0;   /* (the row made whole: counted again) */
			if (srow && vgen) {     /* (the master's count of its writes to the row's 256 bytes: the same, and the same columns -
			                           the row as it was, not read; one row a layer a picture read anyway - docs/27) */
				uint32_t g = vgen[((base + 128 * r) & 0x7fff) >> 7] + *in->vall;   /* (before the row: the master counts after its write) */
				uint32_t *sg = ly->sig[m][r];
#ifdef SC_VGEN_CHECKALL                 /* (a test: every row the counts let go read anyway, docs/27) */
				if (sg[0] == tag && sg[1] == g) vchk = 1;
#else
				if (sg[0] == tag && sg[1] == g) { if (r != vrr) { LPR_SKIP; continue; } vchk = 1; }
				/* (docs/39) Not written, and the lines' left edge a few columns on: the columns that came into the 41
				   are the only ones to go through. Up to V19 every row of the layer was gone through whole each time
				   the scroll passed 8 pixels - 250,000 cycles, a picture lost every 32 frames of a slow scroll. */
				else if (sg[1] == g && nc == 41 && r != vrr && (sg[0] & 0xffffff00u) == (tag & 0xffffff00u) && (sg[0] & 0xff) < 64) {
					int d = (c0 - (int)(sg[0] & 0xff)) & 63;
					if (d >= 1 && d <= 8) pi0 = 41 - d;                  /* (to the right: the last d columns are new) */
					else if (d >= 56) pi1 = 64 - d;                      /* (to the left: the first 64 - d) */
				}
#endif
				/* (docs/42) Written - and by the counts of its eight 8-entry blocks, where. The ruins' scroll: every 64
				   pixels the game writes the map's next strip, 8 columns of every row, ahead of the picture; each row's
				   count moved and all three layers were gone through whole, 3,700 entries for 86 changed - a picture of
				   1.2 frames in the model each 64 frames, 2-4 on the console: the ruins' hitch about once a second.
				   Now only the columns of the blocks written, and those the scroll brought in. The writer raises a
				   block's count before the row's and this side reads them after the row's: a write counted in g has
				   its block's count here; one whose block is counted and its row not yet is in the data read now and
				   leaves the blocks as stored at the row's next count - nothing to go through then. Byte counts: only
				   when the row's count moved by under 200. */
				const volatile uint32_t *vb = in->vblk ? (const volatile uint32_t *)(const void *)(in->vblk + (((base + 128 * r) & 0x7fff) >> 4)) : 0;
				uint32_t *bs = vbs[nbg][m][r];
				uint32_t w0 = 0, w1 = 0;
				if (vb) { w0 = vb[0]; w1 = vb[1]; }             /* (the row's eight counts, two reads past the cache) */
				if (vb && !vchk && sg[1] != g && g - sg[1] < 200u && nc == 41 && r != vrr && (sg[0] & 0xffffff00u) == (tag & 0xffffff00u) && (sg[0] & 0xff) < 64) {
					int d = (c0 - (int)(sg[0] & 0xff)) & 63;
					if (d <= 8 || d >= 56) {
						/* (the columns as a list - the scroll's, then the changed blocks' in the 41: the row's loop goes
						   through these alone, and only their bytes are read fresh) */
						ng = 0;
						if (d >= 1 && d <= 8) { for (int i = 41 - d; i < 41; i++) gl[ng++] = (uint8_t)((c0 + i) & 63); SC_ROW_FRESH(row, 256); }
						else if (d >= 56) { for (int i = 0; i < 64 - d; i++) gl[ng++] = (uint8_t)((c0 + i) & 63); SC_ROW_FRESH(row, 256); }
						uint32_t x0 = w0 ^ bs[0], x1 = w1 ^ bs[1];
						if (x0 | x1) {
							/* (the SH-2's order: block k the k-th byte. docs/46: a block wholly in the 41 - most of them -
							   its eight columns at once; this loop was over a third of the layers' time) */
							const uint8_t xb[8] = { (uint8_t)(x0 >> 24), (uint8_t)(x0 >> 16), (uint8_t)(x0 >> 8), (uint8_t)x0,
							                        (uint8_t)(x1 >> 24), (uint8_t)(x1 >> 16), (uint8_t)(x1 >> 8), (uint8_t)x1 };
							for (int k = 0; k < 8; k++) {
								if (!xb[k]) continue;
								int c = 8 * k, p = (c - c0) & 63, any = 1;
								if (p <= 33) {
									uint8_t *g = gl + ng; ng += 8;
									g[0] = (uint8_t)c; g[1] = (uint8_t)(c + 1); g[2] = (uint8_t)(c + 2); g[3] = (uint8_t)(c + 3);
									g[4] = (uint8_t)(c + 4); g[5] = (uint8_t)(c + 5); g[6] = (uint8_t)(c + 6); g[7] = (uint8_t)(c + 7);
								} else if (p <= 40 || p >= 57) {
									any = 0;
									for (int j = 0; j < 8; j++) if (((p + j) & 63) < 41) { gl[ng++] = (uint8_t)(c + j); any = 1; }
								} else any = 0;
								if (any && !d) SC_ROW_FRESH(row + 16 * k, 32);
							}
						}
					}
				}
				if (vb) { bs[0] = w0; bs[1] = w1; }
#ifdef SC_DBGB
				{ uint32_t bA = sc_prof_clock(); o->dbgt[3] += (uint16_t)(bA - b0); b0 = bA; }
#endif
				sg[0] = tag; sg[1] = g;
				if (ng < 0) SC_ROW_FRESH(row, 256);   /* (the row's data no older than its count: the cache may hold it from another layer) */
#ifdef SC_BLK_CHECK                     /* (a test, docs/42: the columns not gone through must be as they were) */
				if (ng >= 0) {
					uint8_t gk[64]; for (int i = 0; i < 64; i++) gk[i] = 0;
					for (int i = 0; i < ng; i++) gk[gl[i]] = 1;
					SC_ROW_FRESH(row, 256);
					for (int i = 0, c = c0; i < nc; i++, c = (c + 1) & 63)
						if (!gk[c] && srow[c] != SC_PAIR(row + 2 * c)) {
							const volatile uint32_t *gp = &vgen[((base + 128 * r) & 0x7fff) >> 7]; int t = 20000;
							while (t && *gp + *in->vall == g) t--;
							if (!t && !o->vbad++) o->vbad_row = ((base + 128 * r) & 0x7fff) >> 7;
							ng = -1; break;
						}
				}
#endif
#ifdef SC_PART_CHECK                    /* (a test, docs/39: the columns not gone through must be as they were - vbad counts one that is not) */
				if (pi0 || pi1 != nc) for (int i = 0, c = c0; i < nc; i++, c = (c + 1) & 63)
					if ((i < pi0 || i >= pi1) && srow[c] != SC_PAIR(row + 2 * c)) {
						const volatile uint32_t *gp = &vgen[((base + 128 * r) & 0x7fff) >> 7]; int t = 20000;   /* (the master between its write and its count: not counted) */
						while (t && *gp + *in->vall == g) t--;
						if (!t && !o->vbad++) o->vbad_row = ((base + 128 * r) & 0x7fff) >> 7;
						pi0 = 0; pi1 = nc; break;
					}
#endif
			} else if (srow) {      /* (the row as it was last time: nothing to do) */
				uint32_t s1 = 0, s2 = 0;
				/* (two runs - to the row's end, then from its start - no wrap in the loop; a rotate by one: the SH-2 has
				   no barrel shifter, a rotate by 5 cost five instructions an entry - docs/24) */
				{ int n1 = nc < 64 - c0 ? nc : 64 - c0;
				  const uint16_t *p = row + 2 * c0, *pe = p + 2 * n1;
				  for (; p < pe; p += 2) { uint32_t key = SC_PAIR(p); s1 += key; s2 = (s2 << 1 | s2 >> 31) ^ key; }
				  for (p = row, pe = row + 2 * (nc - n1); p < pe; p += 2) { uint32_t key = SC_PAIR(p); s1 += key; s2 = (s2 << 1 | s2 >> 31) ^ key; } }
				uint32_t *sg = ly->sig[m][r];
				if (sg[0] == tag && sg[1] == s1 && sg[2] == s2) continue;
				sg[0] = tag; sg[1] = s1; sg[2] = s2;
			}
#ifdef SC_DBGCNT
			o->dbg[pi0 || pi1 != nc || ng >= 0 ? 1 : 0]++; o->dbg[2] += (uint32_t)(ng >= 0 ? ng : pi1 - pi0);
#endif
#ifdef SC_LPROF
			sc_lprof2[nbg][2] += (uint32_t)(ng >= 0 ? ng : pi1 - pi0);
#endif
			SC_YIELD(nbg);                    /* (and before each row gone through) */
#ifdef SC_DBGB
			b1 = sc_prof_clock();
#endif
			/* (docs/46: the entries in two small functions - row_scan, row_chg - so the loop keeps its values in registers:
			   in the one function, an entry gone through was ~40 instructions, most of them the loop's values to and from
			   the stack; a changed one ~285, two of its three lookups calls) */
			{ struct rx x; x.o = o; x.in = in; x.ly = ly; x.nbg = nbg; x.m = m; x.r = r; x.srow = srow; x.vchk = vchk;
			  x.vrow = ((base + 128 * r) & 0x7fff) >> 7; x.vgen = vgen;
			  if (srow) row_scan(&x, row, gl, ng, pi0, pi1, (c0 + pi0) & 63);
			  else for (int i = pi0, c = (c0 + pi0) & 63; i < pi1; i++, c = (c + 1) & 63) name_make(&x, c, SC_PAIR(row + 2 * c)); }
#ifdef SC_DBGB
			SC_DBGB_END;
#endif
#ifdef SC_LPROF
			sc_lprof2[nbg][1]++; sc_lprof2[nbg][3] += (uint16_t)(sc_prof_clock() - lr_t);
#endif
		}
	}
	LPT(1);
#ifndef SC_NO_PURGE                 /* (a test: the unseen entries keep their cells, as up to V17) */
	if (refmode) {
		static uint8_t prr_a[4]; int pr = prr_a[nbg] = (uint8_t)((prr_a[nbg] + 1) & 63);
		for (int m = 0; m < SC_MAPS; m++) {
			if (!ly->src[m]) continue;
			int live = lv[m];
			int c0 = !live || xm[m] < 0 || xm[m] >= 64 ? 0 : xm[m], nc = !live || xm[m] < 0 || xm[m] >= 64 ? 64 : 41;
			for (int r = purge_all ? 0 : pr, re = purge_all ? 64 : pr + 1; r < re; r++) {
				SC_YIELD(nbg);
				int keep = live && need[m][r];
				if (!purge_all && tused < (keep ? SC_PURGE_COLS : SC_PURGE_ROWS)) continue;   /* (cells to spare: kept) */
				uint8_t cur = (uint8_t)(!keep ? 0 : nc == 64 ? 0x40 : 0x80 | c0);
				if (pclean[nbg][m][r] == cur) continue;
				pclean[nbg][m][r] = cur;
				if (keep && nc == 64) continue;
				uint32_t *srow = ly->src[m] + r * 64; int any = 0;
				for (int c = 0; c < 64; c++) {
					uint32_t old = srow[c];
					if (old == 0xffffffffu) continue;
					if (keep && ((c - c0) & 63) < nc) continue;
					name_drop(o, nbg, m, r, old); srow[c] = 0xffffffffu; any = 1;
				}
#ifdef SC_DBGCNT
				o->dbg[5]++;
#endif
				/* (docs/39: a shown row keeps its mark - what went is outside the columns it was made for this picture, and
				   comes back only as new columns, which are gone through. With the mark gone every row was gone through
				   whole at the next 8 pixels of scroll) */
				if (any) { if (!keep) ly->sig[m][r][0] = 0; o->tpurged++; }
			}
		}
	}
#endif
	if (nbg == 1) {
		int g1 = 0, g2 = 0;
		for (int m = 0; m < SC_MAPS; m++) for (int r = 0; r < 64; r++) if (need[m][r]) { g1 |= pf2_grp[0][m][r]; g2 |= pf2_grp[1][m][r]; }
		ly->special = (uint8_t)(g2 && !g1 ? 1 : 2);
		if (g1 && g2) o->warn |= 4;                  /* (both in one picture: group 2's pens 1-7 behind the sprites) */
	}
	LPT(2);
}

/* A picture in two parts (docs/40): the layers - the names and tile cells, sc_layers - and the sprites, sc_sprites.
   sc_frame is both. A caller with SC_YIELD(nbg) is called from the layers' part before each name made again, and may
   call sc_sprites there for a later frame's sprite list: where a whole screen of names changes at once the layers'
   part takes several frames, and the sprites go on moving over the old layers meanwhile. sc_sprites' adv: 0 when the
   list made before was never shown (its cells and the shown list's stay safe from a new sprite). */
void sc_layers(struct sc_out *o, const struct sc_in *in)
{
	o->frame++; if (!o->frame) o->frame = 1; o->tnew = o->tmiss_full = 0; o->warn = 0; vrr_pic++;
#ifdef SC_NAME_PUT
	quar_i ^= 1; for (int i = 0; i < SC_TCELLS / 32; i++) quar[quar_i][i] = 0;   /* (the cells freed two pictures ago: free again) */
#endif
#ifndef SC_NO_CRAM                         /* (the game build reads the palette itself at the upload: main.c) */
	for (int i = 0; i < 1024; i++) o->cram[i] = in->pal[i] & 0x7fff;
	o->back = o->cram[0];
#endif
#ifdef SC_PROF
	sc_prof[0] = sc_prof_clock();
	for (int n = 0; n < 4; n++) { layer(o, in, n); sc_prof[1 + n] = sc_prof_clock(); }
#else
	for (int n = 0; n < 4; n++) layer(o, in, n);
#endif
	purge_all = o->tmiss_full != 0;          /* (no cell for a tile: every unseen entry let go with the next picture - docs/37) */
	if (o->tmiss_full) o->tmiss_pics++;
	if (o->vbad && !vgen_off) { vgen_off = 1; for (int l = 0; l < 4; l++) for (int m = 0; m < SC_MAPS; m++) for (int r = 0; r < 64; r++) o->nbg[l].sig[m][r][0] = 0; }
}

/* (docs/44) line[] from the raster parts, for a layer whose lines were not written (lfill 0): a line in no part off,
   its other fields as they were */
void sc_fill_lines(struct sc_layer *ly)
{
	if (ly->lfill) return;
	for (int k = 0; k < SC_LINES; k++) ly->line[k].on = 0;
	for (int i = 0; i < ly->lnp && i < 8; i++) {
		const int16_t *q = ly->lpart[i]; int y = q[4];
		for (int k = q[0]; k <= q[1]; k++) { struct sc_line *ln = &ly->line[k]; ln->on = 1; ln->map = (uint8_t)q[2]; ln->x = q[3]; ln->y = (int16_t)y; y = (y + 1) & 511; }
	}
	ly->lfill = 1;
}

void sc_sprites(struct sc_out *o, const struct sc_in *in, int adv)
{
	if (adv) { sfr++; if (!sfr) sfr = 1; }
	o->snew = o->smiss_full = 0; o->warn &= ~8;
	/* the sprites: the M92's order (layer 0-7, the list, a sprite's columns and rows), sent in reverse */
	o->sprio[0] = P_BASE + 3; o->sprio[1] = P_BASE;
	/* (the commands are written from the top of cmd[] down: the M92's first sprite ends last, as VDP1 must draw it -
	   no copy in reverse, docs/26) */
	struct sc_cmd *const top = o->cmd + SC_MAXCMD; struct sc_cmd *cp = top;
	const uint16_t *src = in->sbuf;
	/* (the list once: each entry's place, by layer in the list's order) */
	static uint16_t ent[256]; int nent[8] = { 0 }, first[9], ne = 0;
	/* (docs/44: an entry whose rows are all above or below the screen - the game parks unused ones there - is left out
	   here, by the test the loop below makes; up to V23 every entry of the list was sorted and gone through) */
	for (int offs = 0; offs < in->sprite_list && ne < 256;) {
		uint16_t w = src[offs]; int y0 = 384 - 16 - (w & 0x1ff) - 8, nrow = 1 << ((w >> 9) & 3);
		if (!(y0 <= -16 || y0 - 16 * (nrow - 1) >= SC_LINES)) { ent[ne++] = (uint16_t)offs; nent[(w >> 13) & 7]++; }
		offs += 4 << ((w >> 11) & 3);
	}
	static uint16_t ordb[256]; const uint16_t *ord = ordb; first[0] = 0; for (int l = 0; l < 8; l++) first[l + 1] = first[l] + nent[l];
	{ int used = 0; for (int l = 0; l < 8; l++) used += nent[l] != 0;
	  if (used <= 1) ord = ent;                 /* (docs/44: one layer - the list's own order) */
	  else { int at[8]; for (int l = 0; l < 8; l++) at[l] = first[l]; for (int i = 0; i < ne; i++) ordb[at[(src[ent[i]] >> 13) & 7]++] = ent[i]; } }
#ifdef SC_PROF
	sc_prof[5] = sc_prof_clock();
#endif
	uint32_t *const skey = o->skey; uint16_t *const suse = o->suse; const uint16_t frame = sfr;
	for (int i = 0; i < ne; i++) {
		const uint16_t *e = src + ord[i];
		uint16_t w0 = e[0], code = e[1], w2 = e[2];
		int ncol = 1 << ((w0 >> 11) & 3), nrow = 1 << ((w0 >> 9) & 3);
		/* (the sprite's lines: the bottom row at y0, each row 16 above; all off the screen - next sprite) */
		int y0 = 384 - 16 - (w0 & 0x1ff) - 8;
		if (y0 <= -16 || y0 - 16 * (nrow - 1) >= SC_LINES) continue;
		int flipx = (w2 >> 8) & 1, flipy = (w2 >> 9) & 1;
		uint16_t colr = (uint16_t)((((w2 >> 7) & 1) ^ 1) << 14 | (w2 & 0x3f) << 4);   /* (docs/46: bit 14 clear - register 0 - over everything: an RGB pixel takes register 0, the diagnostics' text) */ uint8_t flip = (uint8_t)(flipx | flipy << 1);
		int x = ((e[3] & 0x1ff) - 16) & 0x1ff;
		if (flipx) x += 16 * (ncol - 1);
		for (int col = 0; col < ncol; col++, x += flipx ? -16 : 16) {
			int sx0 = x - 80, sx1 = x - 512 - 80;          /* (the two places on the 512-wide circle) */
			int v0 = sx0 > -16 && sx0 < 320, v1 = sx1 > -16 && sx1 < 320;
			if (!v0 && !v1) continue;
			int s = 8 * col + (flipy ? 0 : nrow - 1), ds = flipy ? 1 : -1;
			for (int row = 0, sy = y0; row < nrow; row++, sy -= 16, s += ds) {
				if (sy <= -16 || sy >= SC_LINES) continue;
				if (cp == o->cmd) { o->warn |= 8; continue; }
				/* (a small direct table first, code -> cell, checked by the cell's own key: the big table only on a miss) */
				int sc = (code + s) & 0x7fff, cell, mi = sc & (SC_MEMO - 1);
				if (memo_code[mi] == (uint16_t)sc && skey[cell = memo_cell[mi]] == (uint32_t)sc) suse[cell] = frame;
				else { cell = spr_cell(o, in, sc); if (cell < 0) continue; memo_code[mi] = (uint16_t)sc; memo_cell[mi] = (uint16_t)cell; }
				for (int k = 0; k < 2; k++) {
					if (!(k ? v1 : v0)) continue;
					if (cp == o->cmd) { o->warn |= 8; break; }
					--cp; cp->x = (int16_t)(k ? sx1 : sx0); cp->y = (int16_t)sy; cp->colr = colr; cp->cell = (uint16_t)cell; cp->flip = flip;
				}
			}
		}
	}
#ifdef SC_PROF
	sc_prof[6] = sc_prof_clock();
#endif
	o->cmds = cp; o->ncmd = (int)(top - cp);
	if (o->smiss_full) o->smiss_pics++;
}

void sc_frame(struct sc_out *o, const struct sc_in *in)
{
	sc_layers(o, in);
	sc_sprites(o, in, 1);
}
