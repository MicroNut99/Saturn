/* satconv.c - the M92's picture as VDP1 / VDP2 data (satconv.h, docs/15). */
#include "satconv.h"
/* (no C library on the Saturn's side) */
static void sc_set(void *d, int v, unsigned long n) { unsigned char *p = d; while (n--) *p++ = (unsigned char)v; }

/* (a word whose bytes, high first, are to be stored in memory order: as it is on the big-endian SH-2) */
static uint32_t sc_be32(uint32_t v)
{
	const union { uint32_t w; uint8_t b[4]; } t = { 1 };
	return t.b[0] ? (v >> 24 | (v >> 8 & 0xff00) | (v << 8 & 0xff0000) | v << 24) : v;
}
enum { P_BASE = 2 };                        /* every layer and the sprites; PF2's front dots +1, PF1's front +2 */
enum { V_FULL = 0, V_LOW = 1, V_HIGH = 2, V_NONE = 3 };   /* a tile's cell: all pens, pens 1-7, pens 8-15, none */

/* the tile cache: (code << 2 | variant) -> cell; open addressing, a cell's key kept beside it to remove it */
#define HT 16384
/* (the tables' places: the caller's, sc_tables(), else arrays here - the Saturn's build puts them in spare memory) */
#ifndef SC_NO_OWN_TABLES
static uint32_t ht_key_a[HT]; static uint16_t ht_cell_a[HT]; static int16_t scode_cell_a[32768];
#else
#define ht_key_a 0
#define ht_cell_a 0
#define scode_cell_a 0
#endif
static uint32_t *ht_key = ht_key_a; static uint16_t *ht_cell = ht_cell_a; static int16_t *scode_cell = scode_cell_a;
void sc_tables(uint32_t *key, uint16_t *cell, int16_t *scell)
{
	ht_key = key ? key : ht_key_a; ht_cell = cell ? cell : ht_cell_a; scode_cell = scell ? scell : scode_cell_a;
}
static unsigned hsh(uint32_t k) { return (k * 2654435761u) >> 18; }
static int ht_find(uint32_t k)
{
	unsigned h = hsh(k);
	while (ht_key[h] != 0xffffffffu) { if (ht_key[h] == k) return ht_cell[h]; h = (h + 1) & (HT - 1); }
	return -1;
}
static void ht_put(uint32_t k, int cell)
{
	unsigned h = hsh(k);
	while (ht_key[h] != 0xffffffffu) h = (h + 1) & (HT - 1);
	ht_key[h] = k; ht_cell[h] = (uint16_t)cell;
}
static void ht_del(uint32_t k)
{
	unsigned h = hsh(k);
	while (ht_key[h] != k) { if (ht_key[h] == 0xffffffffu) return; h = (h + 1) & (HT - 1); }
	/* (backward-shift deletion: the entries after it that belong before it move up) */
	unsigned j = h;
	for (;;) {
		ht_key[h] = 0xffffffffu;
		for (;;) {
			j = (j + 1) & (HT - 1);
			if (ht_key[j] == 0xffffffffu) return;
			unsigned i = hsh(ht_key[j]);
			if ((h <= j) ? (h < i && i <= j) : (h < i || i <= j)) continue;
			break;
		}
		ht_key[h] = ht_key[j]; ht_cell[h] = ht_cell[j]; h = j;
	}
}
static unsigned tvict = 1;

static int tile_cell(struct sc_out *o, const struct sc_in *in, int code, int var)
{
	if (var == V_NONE) return 0;
	uint32_t k = (uint32_t)code << 2 | (uint32_t)var;
	int c = ht_find(k);
	if (c >= 0) { o->tuse[c] = o->frame; return c; }
	/* a cell not used this frame (cell 0: blank, kept) */
	int tries = 0;
	while (o->tuse[tvict] == o->frame) { tvict = tvict + 1 < SC_TCELLS ? tvict + 1 : 1; if (++tries >= SC_TCELLS) { o->tmiss_full++; return 0; } }
	c = (int)tvict; tvict = tvict + 1 < SC_TCELLS ? tvict + 1 : 1;
	if (o->tkey[c] != 0xffffffffu) ht_del(o->tkey[c]);
	static const uint8_t blank[128];
	const uint8_t *src = !in->tidx ? in->tiles + (unsigned long)code * 32 : in->tidx[code] ? in->tiles + (unsigned long)(in->tidx[code] - 1) * 32 : blank;
	union { uint8_t b[32]; uint32_t w[8]; } t;
	for (int i = 0; i < 32; i++) {
		uint8_t b = src[i], hi = b >> 4, lo = b & 15;
		if (var == V_LOW) { if (hi >= 8) hi = 0; if (lo >= 8) lo = 0; }
		else if (var == V_HIGH) { if (hi < 8) hi = 0; if (lo < 8) lo = 0; }
		t.b[i] = (uint8_t)(hi << 4 | lo);
	}
	volatile uint32_t *d = (volatile uint32_t *)(o->tcell + (unsigned long)c * 32);
	for (int i = 0; i < 8; i++) d[i] = t.w[i];
	o->tkey[c] = k; o->tuse[c] = o->frame; ht_put(k, c); o->tnew++;
	return c;
}

/* the sprite cache: a direct table (32,768 codes) -> cell */
static unsigned svict;
static int spr_cell(struct sc_out *o, const struct sc_in *in, int code)
{
	int c = scode_cell[code];
	if (c >= 0) { o->suse[c] = o->frame; return c; }
	int tries = 0;
	while (o->suse[svict] == o->frame) { svict = (svict + 1) % SC_SCELLS; if (++tries >= SC_SCELLS) { o->smiss_full++; return -1; } }
	c = (int)svict; svict = (svict + 1) % SC_SCELLS;
	if (o->skey[c] != 0xffffffffu) scode_cell[o->skey[c]] = -1;
	static const uint32_t blank[32];
	if (in->soff && in->sidx && in->sidx[code]) {
		const uint32_t *z = (const uint32_t *)(in->sprs + in->soff[in->sidx[code] - 1]);
		volatile uint32_t *d = (volatile uint32_t *)(o->scell + (unsigned long)c * 128);
		for (int q = 0; q < 4; q++) {
			const uint8_t *zb = (const uint8_t *)z++;
			uint32_t mk = (uint32_t)zb[0] << 24 | (uint32_t)zb[1] << 16 | (uint32_t)zb[2] << 8 | zb[3];   /* (big-endian) */
			const uint8_t *b = (const uint8_t *)z; int n = 0;
			for (int w = 0; w < 8; w++) {
				uint32_t v = 0;
				for (int k = 0; k < 4; k++) { v <<= 8; if (mk & 0x80000000u) v |= b[n++]; mk <<= 1; }
				d[8 * q + w] = sc_be32(v);
			}
			z += (n + 3) >> 2;
		}
	} else {
		const uint8_t *src = !in->sidx ? in->sprs + (unsigned long)code * 128 : in->sidx[code] ? in->sprs + (unsigned long)(in->sidx[code] - 1) * 128 : (const uint8_t *)blank;
		volatile uint32_t *d = (volatile uint32_t *)(o->scell + (unsigned long)c * 128);
		for (int i = 0; i < 32; i++) d[i] = ((const uint32_t *)src)[i];   /* (the packs are 4-byte aligned) */
	}
	o->skey[c] = (uint32_t)code; o->suse[c] = o->frame; scode_cell[code] = (int16_t)c; o->snew++;
	return c;
}

void sc_init(struct sc_out *o)
{
	uint8_t *tc = o->tcell, *scl = o->scell; uint32_t *nm[4][SC_MAPS];
	for (int n = 0; n < 4; n++) for (int m = 0; m < SC_MAPS; m++) nm[n][m] = o->nbg[n].name[m];
	sc_set(o, 0, sizeof *o);
	o->tcell = tc; o->scell = scl;
	for (int n = 0; n < 4; n++) for (int m = 0; m < SC_MAPS; m++) o->nbg[n].name[m] = nm[n][m];
	/* (the blank cell 0) */
	if (tc) for (int i = 0; i < 8; i++) ((volatile uint32_t *)tc)[i] = 0;
	for (int i = 0; i < HT; i++) ht_key[i] = 0xffffffffu;
	for (int i = 0; i < SC_TCELLS; i++) { o->tkey[i] = 0xffffffffu; o->tuse[i] = 0; }
	for (int i = 0; i < SC_SCELLS; i++) { o->skey[i] = 0xffffffffu; o->suse[i] = 0; }
	for (int i = 0; i < 32768; i++) scode_cell[i] = -1;
	tvict = 1; svict = 0;
	o->frame = 1;
}

/* which NBG shows which playfield, and how a tile's priority group picks its cell there */
static const int nbg_pf[4] = { 0, 1, 0, 2 };           /* NBG0 PF1 back, NBG1 PF2, NBG2 PF1 front, NBG3 PF3 */
static int variant(int nbg, int grp)
{
	switch (nbg) {
	case 0: return grp == 0 ? V_FULL : grp == 1 ? V_LOW : V_NONE;     /* PF1's back */
	case 2: return grp == 0 ? V_NONE : grp == 1 ? V_HIGH : V_FULL;    /* PF1's front */
	default: return V_FULL;                                           /* PF2 (group 1: the special bit), PF3 */
	}
}

static void layer(struct sc_out *o, const struct sc_in *in, int nbg)
{
	struct sc_layer *ly = &o->nbg[nbg];
	int L = nbg_pf[nbg];
	ly->prio = (uint8_t)(nbg == 2 ? P_BASE + 2 : P_BASE);
	ly->special = nbg == 1; ly->opaque = nbg == 3;
	ly->nmap = 0;
	for (int k = 0; k < SC_LINES; k++) ly->line[k].on = 0;
	/* the rows of each map the lines show (to build only those) */
	uint8_t need[SC_MAPS][64]; sc_set(need, 0, sizeof need);
	for (int s = 0; s < in->nseg; s++) {
		const struct sc_seg *sg = &in->seg[s];
		uint16_t mc = sg->ports[12 + L];
		if (mc & 0x10) continue;                      /* (disabled) */
		if (mc & 0x44) o->warn |= 1;                 /* (rowscroll, wide: not seen in the game - docs/14) */
		int base = mc & 3, m;
		for (m = 0; m < ly->nmap; m++) if (ly->base[m] == base) break;
		if (m == ly->nmap) { if (m == SC_MAPS) { o->warn |= 2; continue; } ly->base[m] = (uint8_t)base; ly->nmap++; }
		int scrolly = sg->ports[4 * L], scrollx = sg->ports[4 * L + 2];
		for (int sy = sg->y0; sy <= sg->y1; sy++) {
			int k = sy - 8;
			if (k < 0 || k >= SC_LINES) continue;
			struct sc_line *ln = &ly->line[k];
			ln->on = 1; ln->map = (uint8_t)m;
			ln->x = (int16_t)((80 - 2 * L + scrollx) & 511);
			ln->y = (int16_t)((sy + 128 + scrolly) & 511);
			need[m][ln->y >> 3] = 1;
		}
	}
	/* the names: only the rows shown, only the 41 columns from each line's left edge (all 64 if the X differ) */
	for (int m = 0; m < ly->nmap; m++) {
		int base = ly->base[m] * 0x2000;
		for (int r = 0; r < 64; r++) {
			if (!need[m][r]) continue;
			for (int c = 0; c < 64; c++) {
				int w = (base + 2 * (r * 64 + c)) & 0x7fff;
				uint16_t attr = in->vram[(w + 1) & 0x7fff];
				int code = (in->vram[w] + ((attr & 0x8000) << 1)) & 0xffff;
				int grp = (attr & 0x100) ? 2 : (attr & 0x80) ? 1 : 0;
				int cell = tile_cell(o, in, code, variant(nbg, grp));
				uint32_t nm = (uint32_t)cell | (uint32_t)(attr & 0x3f) << 16;
				if (attr & 0x200) nm |= 1u << 30;
				if (attr & 0x400) nm |= 1u << 31;
				if (nbg == 1 && grp == 1) nm |= 1u << 29;
				if (nbg == 1 && grp == 2) o->warn |= 4;   /* (PF2's group 2: all pens in front - not seen) */
				ly->name[m][r * 64 + c] = nm;
			}
		}
	}
}

void sc_frame(struct sc_out *o, const struct sc_in *in)
{
	o->frame++; if (!o->frame) o->frame = 1; o->tnew = o->snew = o->tmiss_full = o->smiss_full = 0; o->warn = 0;
	for (int i = 0; i < 1024; i++) o->cram[i] = in->pal[i] & 0x7fff;
	o->back = o->cram[0];
	for (int n = 0; n < 4; n++) layer(o, in, n);
	/* the sprites: the M92's order (layer 0-7, the list, a sprite's columns and rows), sent in reverse */
	o->sprio[0] = P_BASE; o->sprio[1] = P_BASE + 3;
	static struct sc_cmd tmp[SC_MAXCMD]; int n = 0;
	const uint16_t *src = in->sbuf;
	for (int layer_ = 0; layer_ < 8; layer_++)
		for (int offs = 0; offs < in->sprite_list;) {
			int x = src[offs + 3] & 0x1ff, y = src[offs + 0] & 0x1ff;
			int code = src[offs + 1], color = src[offs + 2] & 0x3f;
			int top = (src[offs + 2] >> 7) & 1;
			int cur = (src[offs + 0] >> 13) & 7;
			int flipx = (src[offs + 2] >> 8) & 1, flipy = (src[offs + 2] >> 9) & 1;
			int ncol = 1 << ((src[offs + 0] >> 11) & 3), nrow = 1 << ((src[offs + 0] >> 9) & 3);
			offs += 4 * ncol;
			if (layer_ != cur) continue;
			x = (x - 16) & 0x1ff; y = 384 - 16 - y;
			if (flipx) x += 16 * (ncol - 1);
			for (int col = 0; col < ncol; col++) {
				int s = 8 * col;
				if (!flipy) s += nrow - 1;
				for (int row = 0; row < nrow; row++) {
					for (int k = 0; k < 2; k++) {
						int sx = x - 512 * k - 80, sy = y - row * 16 - 8;
						if (sx <= -16 || sx >= 320 || sy <= -16 || sy >= SC_LINES) continue;
						if (n == SC_MAXCMD) { o->warn |= 8; continue; }
						int cell = spr_cell(o, in, (code + s) & 0x7fff);
						if (cell < 0) continue;
						tmp[n].x = (int16_t)sx; tmp[n].y = (int16_t)sy;
						tmp[n].colr = (uint16_t)(top << 14 | color << 4);
						tmp[n].cell = (uint16_t)cell; tmp[n].flip = (uint8_t)(flipx | flipy << 1);
						n++;
					}
					s += flipy ? 1 : -1;
				}
				x += flipx ? -16 : 16;
			}
		}
	for (int i = 0; i < n; i++) o->cmd[i] = tmp[n - 1 - i];
	o->ncmd = n;
}
