/* satconv.h - the M92's picture turned into what VDP1 and VDP2 draw (R-Type Leo Saturn, docs/14-15). Plain C: the
   same code runs on the slave SH-2 and in the PC's checker (satcheck.cpp), which draws its output with a model of the
   VDP features used and compares it with MAME's picture.

   The Saturn's picture:
   - colour RAM: the M92's 1,024 colours as they are (xBGR 555 both);
   - NBG0 = PF1's front, NBG1 = PF2, NBG2 = PF1's back, NBG3 = PF3, 16-colour 8 x 8 cells, 2-word names; NBG1's group 1
     tiles carry VDP2's special priority bit (per-dot, colour codes 8-15 a step up);
   - VDP1: a command a 16 x 16 sprite cell, 16-colour bank mode, in the reverse of the M92's order;
   - each layer's lines: scroll X / Y and which of its maps (a raster split can change the VRAM base).
   Cells (tiles and their split variants, sprite cells) are caches over the graphics in RAM. */
#ifndef SATCONV_H
#define SATCONV_H
#include <stdint.h>

#define SC_LINES 240               /* the visible lines (M92 lines 8-247) */
#define SC_MAPS 2                  /* maps a layer (VRAM bases a frame) */
#define SC_TCELLS 8192             /* VDP2 cells for tiles (8 x 8, 32 bytes): 256 KB */
#define SC_SCELLS 2048             /* VDP1 cells for sprites (16 x 16, 128 bytes): 256 KB */
#define SC_MAXCMD 2048

/* the M92's state for one frame: VRAM, palette, sprite buffer at the frame's end; the raster parts with the ports as
   each was drawn (MAME draws lines y0-y1 with that part's registers) */
struct sc_seg { int y0, y1; uint16_t ports[16]; };
struct sc_in {
	const uint16_t *vram, *pal, *sbuf;
	int sprite_list;
	int nseg; struct sc_seg seg[8];
	const uint8_t *tiles;           /* 65,536 tiles, 32 bytes each: 8 rows of 4 bytes, the left pixel the high nibble */
	const uint8_t *sprs;            /* 32,768 sprites, 128 bytes each: 16 rows of 8 bytes */
	const uint16_t *tidx, *sidx;    /* (a pack holding some of them: a code's place in tiles / sprs + 1, 0 if not
	                                   there - drawn blank; NULL: all of them, in order) */
};

struct sc_line { uint8_t on, map; int16_t x, y; };   /* x, y: the map's pixel at the line's left edge */
struct sc_layer {
	uint32_t name[SC_MAPS][64 * 64];   /* 2-word pattern names: VF 31, HF 30, special priority 29, palette 22-16, cell 14-0 */
	uint8_t base[SC_MAPS]; int nmap;   /* the VRAM base each map shows */
	struct sc_line line[SC_LINES];
	uint8_t prio, special, opaque;     /* priority number; special priority per dot (codes 8-15); colour 0 drawn */
};
struct sc_cmd { int16_t x, y; uint16_t colr; uint16_t cell; uint8_t flip; };   /* colr: priority bit 14, colour bank */
struct sc_out {
	uint16_t cram[1024];
	struct sc_layer nbg[4];
	uint16_t back;                     /* the back screen's colour (the M92's backdrop: colour 0) */
	struct sc_cmd cmd[SC_MAXCMD]; int ncmd;
	uint8_t sprio[2];                  /* priority number of a sprite: normal, over everything */
	/* the caches: cell contents and what they hold */
	/* (the cells 16-byte aligned: they are copied to VRAM by longwords - a misaligned longword is an address error) */
	uint8_t tcell[SC_TCELLS][32] __attribute__((aligned(16))); uint32_t tkey[SC_TCELLS]; uint32_t tuse[SC_TCELLS];
	uint8_t scell[SC_SCELLS][128] __attribute__((aligned(16))); uint32_t skey[SC_SCELLS]; uint32_t suse[SC_SCELLS];
	uint32_t frame;
	/* this frame's figures */
	int tnew, snew, tmiss_full, smiss_full, warn;
};

void sc_init(struct sc_out *o);
void sc_frame(struct sc_out *o, const struct sc_in *in);
#endif
