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

#define GM_V33 0x00200000u
#define GM_G_AT 0x025B8000u
/* satconv's hash table in the cart after the graphics; what each map name was made from (4 layers x 2 maps x 16 KB)
   in the V33's memory where R-Type Leo has nothing: C0000-CFFFF (unused) and E0000-EFFFF (page E's copy - page E is in
   RAM-H) */
#define GM_HT_KEY 0x027F8000u                      /* 8,192 x 4 (its cells: main.c, RAM-H - docs/22) */
#define GM_G3_VRAM 0x25E30000u                     /* G3.BIN (packed sprites past the cart's room, up to 64 KB): VDP2 VRAM 0x30000 */
#define GM_G2_VRAM 0x25E65000u                     /* G2.BIN (the sprites' bitmap, map, offsets): VDP2 VRAM 0x65000 */
/* (the resume entries' hash table: VDP2 VRAM 0x20000-0x2FFFF, build.sh's V33_HRES_AT - free above the tile cells) */
#define GM_SRC(n, m) (GM_V33 + ((n) < 2 ? 0xC0000u : 0xE0000u) + (((n) & 1) * 2 + (m)) * 0x4000u)
#endif
