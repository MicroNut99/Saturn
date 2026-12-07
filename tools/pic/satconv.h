/* satconv.h - the M92's picture turned into what VDP1 and VDP2 draw (R-Type Leo Saturn, docs/14-15). Plain C: the
   same code runs on the slave SH-2 and in the PC's checker (satcheck.cpp), which draws its output with a model of the
   VDP features used and compares it with MAME's picture.

   The Saturn's picture:
   - colour RAM: the M92's 1,024 colours as they are (xBGR 555 both);
   - NBG0 = PF1 (group 2's tiles with VDP2's special priority bit, per character: a step up - docs/31), NBG1 = PF2
     (group 1's tiles with the bit, per dot: colour codes 8-15 a step up), NBG2 = PF1 group 1's pens 8-15, NBG3 = PF3;
     16-colour 8 x 8 cells, 2-word names;
   - VDP1: a command a 16 x 16 sprite cell, 16-colour bank mode, in the reverse of the M92's order;
   - each layer's lines: scroll X / Y and which of its maps (a raster split can change the VRAM base).
   Cells (tiles and their split variants, sprite cells) are caches over the graphics in RAM. */
#ifndef SATCONV_H
#define SATCONV_H
#include <stdint.h>

#define SC_LINES 240               /* the visible lines (M92 lines 8-247) */
#define SC_MAPS 2                  /* maps a layer (VRAM bases a frame) */
#ifndef SC_TCELLS                   /* (a test may make them few: docs/37) */
#define SC_TCELLS 4096             /* VDP2 cells for tiles (8 x 8, 32 bytes): 128 KB */
#define SC_SCELLS 2048             /* VDP1 cells for sprites (16 x 16, 128 bytes): 256 KB */
#endif
#define SC_MAXCMD 2048

/* the M92's state for one frame: VRAM, palette, sprite buffer at the frame's end; the raster parts with the ports as
   each was drawn (MAME draws lines y0-y1 with that part's registers) */
struct sc_seg { int y0, y1; uint16_t ports[16]; };
struct sc_in {
	const uint16_t *vram, *pal, *sbuf;
	const uint16_t *rs[2];             /* (PF1's, PF2's rowscroll table as the frame ended, 512 words - or 0: VRAM's own; docs/33) */
	int sprite_list;
	int nseg; struct sc_seg seg[8];
	const uint8_t *tiles;           /* 65,536 tiles, 32 bytes each: 8 rows of 4 bytes, the left pixel the high nibble */
	const uint8_t *sprs;            /* 32,768 sprites, 128 bytes each: 16 rows of 8 bytes */
	const uint16_t *tidx, *sidx;    /* (a pack holding some of them: a code's place in tiles / sprs + 1, 0 if not
	                                   there - drawn blank; NULL: all of them, in order) */
	/* (RTG2, docs/22: codes by bitmap - tbm / sbm, 32 codes a word, the first code bit 31; trk / srk the set bits
	   before each word; smap a sprite code's sprite (by its rank), soff that sprite's offset in sprs. Big-endian, as
	   the pack is: the Saturn reads it as it is. tbm set: tiles in code order, the rank is the tile) */
	const uint8_t *tbm, *trk, *sbm, *srk, *smap, *soff2;
	const volatile uint32_t *vgen;     /* (optional: 256 counts, one per 256 bytes of the M92's VRAM, each raised by the
	                                      writer after a write there; vall raised for a write it could not place - docs/27) */
	const volatile uint32_t *vall;
	const volatile uint8_t *vblk;      /* (optional, docs/42: 2,048 counts, one per 32 bytes - 8 entries of a row - raised by the
	                                      writer before the row's count in vgen) */
	const uint8_t *sprs_over; long sprs_cut;   /* (packed sprites at sprs + cut and on are at sprs_over: G3.BIN, docs/25) */
	const uint8_t *tsum, *ssum;     /* (docs/39, optional: the sum of each tile's 32 bytes, by its rank; of each packed
	                                   sprite's 128, by its place - modulo 256. A new cell's source is held against it) */
	const uint32_t *soff;           /* (the game's pack, tools/game/pack_game.py: the sprites packed - sidx's place n at
	                                   sprs + soff[n - 1], four quarters of a 32-bit mask of the non-zero bytes and those
	                                   bytes, each padded to 4; NULL: plain 128-byte cells) */
};

struct sc_line { uint8_t on, map; int16_t x, y; };   /* x, y: the map's pixel at the line's left edge */
struct sc_layer {
	uint32_t *name[SC_MAPS];           /* (the caller's: 64 x 64 2-word pattern names each - VDP2 VRAM on the Saturn):
	                                      VF 31, HF 30, special priority 29, palette 22-16, cell 14-0 */
	uint8_t base[SC_MAPS]; int nmap;   /* the VRAM base each map shows */
	uint8_t bound[SC_MAPS];            /* (docs/40: the map has held a base - it keeps it from picture to picture) */
	uint32_t *src[SC_MAPS];            /* (the caller's, optional: 64 x 64 a map, what each name was made from - the
	                                      M92's attribute << 16 | code word, 0xFFFFFFFF none yet. With them a name is
	                                      made again only when its entry changed, and the tile cells are kept by
	                                      reference counts instead of by the frame that used them; all four layers
	                                      have them or none) */
	struct sc_line line[SC_LINES];
	int lchg;                          /* (line[] not as at the last picture: docs/28) */
	int lnp; int16_t lpart[8][5];
	uint8_t lfill;                     /* (docs/44: line[] written this picture - else only lpart is, sc_fill_lines) */
	/* (with src: each map row's last look - the columns shown, the base and two checksums of their entries; a row
	   whose look is the same is not gone through again) */
	uint32_t sig[SC_MAPS][64][3];
	int non;                        /* (the lines on: the upload's BGON and windows) */
	uint8_t prio, special, opaque;     /* priority number; special priority: 1 per character, 2 per dot (codes 8-15); colour 0 drawn */
};
struct sc_cmd { int16_t x, y; uint16_t colr; uint16_t cell; uint8_t flip; };   /* colr: priority bit 14, colour bank */
struct sc_out {
	uint16_t cram[1024];
	struct sc_layer nbg[4];
	uint16_t back;                     /* the back screen's colour (the M92's backdrop: colour 0) */
	struct sc_cmd cmd[SC_MAXCMD]; int ncmd;
	const struct sc_cmd *cmds;         /* (the ncmd commands in VDP1's order: at the top of cmd[], docs/26) */
	uint8_t sprio[2];                  /* priority number of a sprite: normal, over everything */
	/* the caches: the cells are the caller's (VDP2 / VDP1 VRAM on the Saturn: written there by longwords, 4-byte
	   aligned), what they hold is here */
	uint8_t *tcell, *scell;            /* SC_TCELLS x 32 bytes, SC_SCELLS x 128 bytes */
	uint32_t tkey[SC_TCELLS]; uint16_t tuse[SC_TCELLS];
	uint32_t skey[SC_SCELLS]; uint16_t suse[SC_SCELLS];
	uint16_t frame;                    /* (a cell used this frame has its use = frame: never 0, so 0 is never in use) */
	/* this frame's figures */
	int tnew, snew, tmiss_full, smiss_full, warn;
#if defined(SC_DBGT) || defined(SC_DBGN) || defined(SC_DBGB)
	uint32_t dbgt[4];                  /* (a test, docs/40: a picture's new tile cells - ticks finding a cell and taking its key out, reading, making and writing, putting the key in) */
#endif
#ifdef SC_DBGCNT
	uint32_t dbg[6];                   /* (a test, docs/39 - a picture's: rows gone through whole, in part, entries looked at, entries changed, rows let go, purge entries) */
#endif
	uint32_t rdbad;                    /* (docs/39: cells made from a source that was not its sum's after eight reads) */
	uint32_t rderr, wrerr;             /* (SC_VERIFY: a cell's source read twice not the same, a cell read back not as written - all pictures, docs/31) */
	uint32_t tmiss_pics, smiss_pics, tpurged;   /* (docs/37, all pictures: those with no cell for a tile / a sprite; rows of unseen entries let go) */
	int vbad;                          /* (rows changed that the write counts missed, all pictures: docs/27) */
	int vbad_row;                      /* (the first such row: its 256 bytes' number in the M92's VRAM) */
};

/* sc_init: the caller sets tcell, scell and every layer's name[] after it (sc_init clears the rest) */
void sc_init(struct sc_out *o);
/* (optional, before sc_init: the caches' hash table - 8,192 keys and cells - in memory of the caller's; NULL:
   satconv's own arrays) */
void sc_tables(uint16_t *cell);       /* (the hash table's cells, 16,384 x 2 bytes - the caller's memory; 0: satconv's own) */
void sc_frame(struct sc_out *o, const struct sc_in *in);
/* (docs/40) sc_frame's two parts: the layers, then the sprites (adv: 1 unless the list made before was never shown) */
void sc_layers(struct sc_out *o, const struct sc_in *in);
void sc_sprites(struct sc_out *o, const struct sc_in *in, int adv);
void sc_fill_lines(struct sc_layer *ly);    /* (docs/44: line[] from lpart, for a layer with lfill 0) */
#endif
