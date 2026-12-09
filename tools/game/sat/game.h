/* game.h - R-Type Leo Saturn, the game build (docs/18): what main.c (the machine, the picture) and glue.c (the V33's
   surroundings) share. */
#ifndef GAME_H
#define GAME_H
#include <stdint.h>

/* a frame for the picture: the video ports (80h-9Fh) of each raster part, lines y0-y1 (MAME's lines 0-247) */
struct gm_seg { int16_t y0, y1; uint16_t ports[16]; };
struct gm_frame { int nseg; struct gm_seg seg[8]; uint32_t pal_seq, pal_idx, no, rs, spr, pal_mask; };   /* (pal_mask, docs/46: the 64-byte pieces of the palette that differ from the copy before) */   /* (the palette's copy that goes with it: GM_PSNAP, docs/33) */
extern volatile struct gm_frame gm_frames[2];      /* (the master writes gm_frames[gm_frame_no & 1], cache-through) */
extern volatile uint32_t gm_frame_no;
extern volatile uint32_t gm_vbl;                   /* the Saturn's VBLANK-INs (main.c) */
extern volatile uint16_t gm_pad1, gm_coins;         /* the ports 00h and 02h as the pad makes them */
extern volatile uint32_t gm_fallbacks;             /* V33 instructions run on MAME's core */
extern volatile uint32_t gm_where_m, gm_where_s, gm_fb_from, gm_fb_long;   /* (the stop report: glue.c, main.c) */
void gm_run(void);                                 /* the V33 from its reset, for ever (glue.c) */
void gm_vblank(void);                              /* the Saturn's VBLANK-IN (glue.c, from main.c's interrupt) */
void gm_frame_hook(void);
uint32_t gm_diag(int k);                           /* (glue.c: 0 the M92 frames given, 1 the V33's PS:IP) */                          /* each M92 frame's start (main.c: the pads) */

/* memory: the V33's 1 MB in the low work RAM (rt.h V33_AT); the cart: the cold code at 0x02400000 (game.linker), the
   graphics pack after it */
/* the sound (snd.c, docs/20): the commands queued by the master, done by the slave */
void gm_snd_push(uint8_t c);
int gm_snd_init(const uint8_t *snd_bin, int len);
void gm_snd_service(void);
extern volatile uint32_t gm_snd_stat[4];

/* the high scores in the backup RAM (save.c, docs/21) */
void gm_save_init(void);
void gm_save_step(uint32_t n);
extern volatile uint32_t gm_save_stat;
void gm_save_options(void);
int gm_save_ready(void);
uint8_t gm_peek(uint32_t a);                       /* (a byte of the V33's page E) */
void gm_poke(uint32_t a, uint8_t d);
/* the pad and the options menu (menu.c) */
void gm_menu_init(void);
void gm_pad_frame(void);
uint16_t gm_dsw(void);

#define GM_VER "41"                                /* (the loading screen, the stop report) */
#define GM_V33 0x00200000u
#define GM_G_AT 0x025A8000u                        /* (V18: 120 KB down - the store is 200 KB smaller, the ending's sprites are in the pack: docs/37) */
/* What each map name was made from (4 layers x 2 maps x 16 KB) in the V33's memory where R-Type Leo has nothing:
   C0000-CFFFF (unused) and E0000-EFFFF (page E's copy - page E is in RAM-H). satconv's hash table's keys were in the
   cart after the graphics (docs/22); docs/33: V14 on the console stopped with the cart's contents changed, and those
   keys were the only thing written to the cart after the load - they are now in the V33's memory too, F0000-F7FFF
   (nothing of the M92 there), and **nothing writes to the cart once the files are in it**. FB000-FEFFF: the cart's
   sums by 4 KB (main.c gm_fine_set). */
#define GM_G_END 0x02800000u                       /* (G.BIN's room in the cart ends; its size is pack_game.py's CART, as before) */
#define GM_HT_KEY (GM_V33 + 0xF0000u)              /* satconv's hash table: 16,384 cells x 2 (docs/40; up to V20 its 8,192 keys x 4) */
#define GM_FSUM (GM_V33 + 0xFB000u)                /* up to 1,024 x 8 */
#define GM_SSNAP (GM_V33 + 0xFD000u)               /* the sprite RAM as two frames ended, 2 x 2 KB (docs/33) */
#define GM_RSNAP (GM_V33 + 0xFA000u)               /* the rowscroll tables as two frames ended: PF1's two, PF2's two, 1 KB each (docs/33) */
#define GM_PSNAP (GM_V33 + 0xFE000u)               /* the palette as two frames ended, 2 x 2 KB, and at + 0x1000 each one's number (docs/33) */
#define GM_G3_VRAM 0x25E30000u                     /* G3.BIN (packed sprites past the cart's room, up to 64 KB): VDP2 VRAM 0x30000 */
#define GM_G2_VRAM 0x25E65000u                     /* G2.BIN (the sprites' bitmap, map, offsets): VDP2 VRAM 0x65000 */
/* (the resume entries' hash table: VDP2 VRAM 0x20000-0x2FFFF, build.sh's V33_HRES_AT - free above the tile cells) */
#define GM_SRC(n, m) (GM_V33 + ((n) < 2 ? 0xC0000u : 0xE0000u) + (((n) & 1) * 2 + (m)) * 0x4000u)
#endif
