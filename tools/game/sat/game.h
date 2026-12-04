/* game.h - R-Type Leo Saturn, the game build (docs/18): what main.c (the machine, the picture) and glue.c (the V33's
   surroundings) share. */
#ifndef GAME_H
#define GAME_H
#include <stdint.h>

/* a frame for the picture: the video ports (80h-9Fh) of each raster part, lines y0-y1 (MAME's lines 0-247) */
struct gm_seg { int16_t y0, y1; uint16_t ports[16]; };
struct gm_frame { int nseg; struct gm_seg seg[8]; };
extern volatile struct gm_frame gm_frames[2];      /* (the master writes gm_frames[gm_frame_no & 1], cache-through) */
extern volatile uint32_t gm_frame_no;
extern volatile uint32_t gm_vbl;                   /* the Saturn's VBLANK-INs (main.c) */
extern volatile uint16_t gm_pad1, gm_coins;         /* the ports 00h and 02h as the pad makes them */
extern volatile uint32_t gm_fallbacks;             /* V33 instructions run on MAME's core */
void gm_run(void);                                 /* the V33 from its reset, for ever (glue.c) */
void gm_vblank(void);                              /* the Saturn's VBLANK-IN (glue.c, from main.c's interrupt) */
void gm_frame_hook(void);
uint32_t gm_diag(int k);                           /* (glue.c: 0 the M92 frames given, 1 the V33's PS:IP) */                          /* each M92 frame's start (main.c: the pads) */

/* memory: the V33's 1 MB in the low work RAM (rt.h V33_AT); the cart: the cold code at 0x02400000 (game.linker), the
   graphics pack after it */
#define GM_V33 0x00200000u
#define GM_G_AT 0x025B0000u
/* satconv's tables in the V33's memory where the game has nothing (its 1 MB: C0000-CFFFF is unused by R-Type Leo, the
   page E copy E0000-EFFFF too - page E is in RAM-H - and F0000-F7FFF) */
#define GM_HT_KEY (GM_V33 + 0xE0000u)              /* 16,384 x 4 */
#define GM_HT_CELL (GM_V33 + 0xF0000u)             /* 16,384 x 2 */
#define GM_SCODE (GM_V33 + 0xC0000u)               /* 32,768 x 2 */
#endif
