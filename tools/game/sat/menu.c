/* menu.c - R-Type Leo Saturn, the game build (docs/21): the pad, and the options menu (R-Type Leo 32X MD+FX's, its
   docs/08, 41, 48-50). On the master, in the program's frame hook (main.c):
   - the pad: A / C fire (button 1), B the force (button 2); START tapped = a coin (as X / Y / Z), a press of A, B or
     C = player 1's start as well (docs/40); START held half a second = the menu, the game paused (the master waits in its hook; the picture
     stands, the music's level down, the effects off).
   - the menu: RESUME, LIVES / DIFFICULTY / CONTINUE / DEMO SOUNDS (the board's DIP switches, MAME's settings, read by
     the game when it starts one), the cheats of MiSTer's R-Type Leo (World).mra (poked each frame of a game a player
     started: never on the title or in the demo - MD+FX docs/48, 50), AUTOFIRE, CREDITS. Kept with the high scores
     (save.c).
   The menu is drawn over the picture by VDP1: a box and 8 x 8 characters (a font of our own, after the sprite cells),
   in three colours of the colour RAM's last banks (put back by the next picture). */
#include <jo/jo.h>
#include "game.h"
#include "pg.h"

#define VDP1_VRAM ((volatile uint8_t *)0x25C00000)
#define VDP2_CRAM ((volatile uint16_t *)0x25F00000)
extern volatile uint32_t gm_stat[16];
#define NCV(p) ((volatile uint32_t *)((uint32_t)(p) | 0x20000000u))
/* (the menu runs seldom: its code and font in the cart, .cold - RAM-H is full) */
#define COLD __attribute__((noinline))          /* (up to V15: in the cart. Nothing runs there now - docs/35) */
#define COLDD
#define FONT_AT 0x70000                     /* (VDP1 VRAM: the sprite cells end at 0x60000) */
#define BANK_W 63                           /* colour banks: white, yellow, grey (entry 1); 63's entry 2 the box */
#define BANK_Y 62
#define BANK_G 61

/* ---- the options (save.c keeps them) */
/* (the owner, 6 Dec: "By default: 5 lives, Continue On, Autofire On" - what a console with no saved record starts with) */
#ifndef DIAG_DEF                                     /* (a test build: -DDIAG_DEF=0, the pictures against MAME's without the figures) */
#define DIAG_DEF 1
#endif
uint8_t gm_opt[8] = { 0, 0, 0, 0, 0, 1, DIAG_DEF, 0 };   /* (the owner, later: "3 lives default to start then. Just like the arcade") lives (0 = "3"), difficulty, no continue, demo sounds off, cheats (bits), autofire, no white ship */
enum { O_LIVES, O_DIFF, O_NOCONT, O_NODEMO, O_CHEATS, O_AUTO, O_DIAG, O_CREDLIM };   /* (docs/56: O_CREDLIM in the unused SHIP FLASH byte - 0 FREE, 1-9) */   /* (docs/45: O_DIAG in V18's SHIP FLASH byte) */
/* the DIP switches as port 04h reads them: MAME's default (FFBFh) with the options' bits flipped (as MiSTer's .mra) */
uint16_t gm_dsw(void)
{
	return (uint16_t)(0xffbf ^ (gm_opt[O_LIVES] & 3) ^ (gm_opt[O_DIFF] & 3) << 2 ^ (gm_opt[O_NOCONT] & 1) << 5 ^ (gm_opt[O_NODEMO] & 1) << 6);
}
struct pk { uint32_t a; uint8_t v; };
struct cheat { const char *name; struct pk p[2]; };
static const struct cheat cheats[] = {
	{ "INFINITE LIVES", { { 0xE229A, 0x06 }, { 0, 0 } } },
	{ "INVULNERABLE", { { 0, 0 }, { 0, 0 } } },     /* (docs/41: not a poke of the ship - the game's own switch, gm_cheats) */
	{ "MAXIMUM POWER", { { 0xE2855, 0x38 }, { 0, 0 } } },
};
#define N_CHEAT 3
#define GAME_STATE 0xE229Du
#define CREDITS 0xE003Du                       /* (the game's credits: MAME, 0 before a coin, 1 after - docs/29) */
#define AREA 0xE21D7u
#define NE_PHASE 0xE3822u                      /* (state 5: 50h GAME OVER written, 60h the name's entry - MAME, docs/47) */
#define NE_TAKEN 0xE3899u                      /* (the entry: pilot 1's letters taken, the third ends it) */                          /* (the area byte, docs/34) */
static const uint8_t area_song[] = { 0x01, 0x02, 0x03, 0x04, 0x09, 0x0A };   /* (the song a player's game sends at each area byte's start: MAME, play_end.lua; the demos show bytes 1-5) */

/* ---- the font: 5 x 7, our own */
static const char fchars[] COLDD = " 0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ<>-.:/!()";
static const char *const fbits[] COLDD = {
	".....|.....|.....|.....|.....|.....|.....",
	".###.|#...#|#..##|#.#.#|##..#|#...#|.###.", "..#..|.##..|..#..|..#..|..#..|..#..|.###.", ".###.|#...#|....#|..##.|.#...|#....|#####",
	"####.|....#|....#|.###.|....#|....#|####.", "...#.|..##.|.#.#.|#..#.|#####|...#.|...#.", "#####|#....|####.|....#|....#|#...#|.###.",
	".###.|#....|#....|####.|#...#|#...#|.###.", "#####|....#|...#.|..#..|.#...|.#...|.#...", ".###.|#...#|#...#|.###.|#...#|#...#|.###.",
	".###.|#...#|#...#|.####|....#|....#|.###.",
	".###.|#...#|#...#|#####|#...#|#...#|#...#", "####.|#...#|#...#|####.|#...#|#...#|####.", ".###.|#...#|#....|#....|#....|#...#|.###.",
	"####.|#...#|#...#|#...#|#...#|#...#|####.", "#####|#....|#....|####.|#....|#....|#####", "#####|#....|#....|####.|#....|#....|#....",
	".###.|#...#|#....|#.###|#...#|#...#|.####", "#...#|#...#|#...#|#####|#...#|#...#|#...#", ".###.|..#..|..#..|..#..|..#..|..#..|.###.",
	"..###|...#.|...#.|...#.|...#.|#..#.|.##..", "#...#|#..#.|#.#..|##...|#.#..|#..#.|#...#", "#....|#....|#....|#....|#....|#....|#####",
	"#...#|##.##|#.#.#|#.#.#|#...#|#...#|#...#", "#...#|##..#|#.#.#|#..##|#...#|#...#|#...#", ".###.|#...#|#...#|#...#|#...#|#...#|.###.",
	"####.|#...#|#...#|####.|#....|#....|#....", ".###.|#...#|#...#|#...#|#.#.#|#..#.|.##.#", "####.|#...#|#...#|####.|#.#..|#..#.|#...#",
	".####|#....|#....|.###.|....#|....#|####.", "#####|..#..|..#..|..#..|..#..|..#..|..#..", "#...#|#...#|#...#|#...#|#...#|#...#|.###.",
	"#...#|#...#|#...#|#...#|#...#|.#.#.|..#..", "#...#|#...#|#...#|#.#.#|#.#.#|##.##|#...#", "#...#|#...#|.#.#.|..#..|.#.#.|#...#|#...#",
	"#...#|#...#|.#.#.|..#..|..#..|..#..|..#..", "#####|....#|...#.|..#..|.#...|#....|#####",
	"...#.|..#..|.#...|#....|.#...|..#..|...#.", ".#...|..#..|...#.|....#|...#.|..#..|.#...", ".....|.....|.....|#####|.....|.....|.....",
	".....|.....|.....|.....|.....|.##..|.##..", ".....|.##..|.##..|.....|.##..|.##..|.....", "....#|...#.|...#.|..#..|.#...|.#...|#....",
	"..#..|..#..|..#..|..#..|..#..|.....|..#..", "...#.|..#..|.#...|.#...|.#...|..#..|...#.", ".#...|..#..|...#.|...#.|...#.|..#..|.#...",
};
COLD static void font_init(void)
{
	for (unsigned k = 0; k < sizeof fchars - 1; k++) {
		volatile uint8_t *d = VDP1_VRAM + FONT_AT + k * 32;
		const char *s = fbits[k];
		for (int y = 0; y < 8; y++) for (int x = 0; x < 4; x++) {
			int a = 0, b = 0;
			if (y < 7) { a = 2 * x < 5 && s[y * 6 + 2 * x] == '#'; b = 2 * x + 1 < 5 && s[y * 6 + 2 * x + 1] == '#'; }
			d[y * 4 + x] = (uint8_t)(a << 4 | b);
		}
	}
}
COLD static int fidx(char c) { for (int k = 0; fchars[k]; k++) if (fchars[k] == c) return k; return 0; }

/* ---- the VDP1 list: ours after the game's end mark */
static volatile uint16_t *cmd0, *cmd;       /* (the game's end mark; where ours go) */
COLD static void put_box(int x0, int y0, int x1, int y1)
{
	volatile uint16_t *c = cmd; cmd += 16;
	c[0] = 0x0004; c[1] = 0; c[2] = 0x00C0; c[3] = (uint16_t)((BANK_W << 4) | 2);   /* (register 0: over everything, docs/46) */ c[4] = 0; c[5] = 0;
	c[6] = (uint16_t)x0; c[7] = (uint16_t)y0; c[8] = (uint16_t)x1; c[9] = (uint16_t)y0; c[10] = (uint16_t)x1; c[11] = (uint16_t)y1;
	c[12] = (uint16_t)x0; c[13] = (uint16_t)y1;
}
COLD static void put_text(int x, int y, const char *s, int bank)
{
	for (; *s; s++, x += 8) {
		if (*s == ' ') continue;
		volatile uint16_t *c = cmd; cmd += 16;
		c[0] = 0; c[1] = 0; c[2] = 0x0080; c[3] = (uint16_t)(bank << 4);
		c[4] = (uint16_t)((FONT_AT + fidx(*s) * 32) >> 3); c[5] = 0x0108; c[6] = (uint16_t)x; c[7] = (uint16_t)y;
	}
}

/* ---- the menu */
enum { M_RESUME, M_LIVES, M_DIFF, M_CONT, M_CREDLIM, M_DEMO, M_CHEAT, M_AUTO = M_CHEAT + N_CHEAT, M_DIAG, M_MUSIC, M_CREDITS, M_N };
/* (docs/47, the owner: "a simple CDDA audio player just for the built in music" - the disc's tracks 2-11, snd.c's
   songs[] in that order; the titles the owner's soundtrack's, R-Type Leo 32X MD+FX docs/03) */
#define N_SONG 10
static const char *const song_name[N_SONG] = { "START DEMO", "PARADISE PLANET", "RED-HOT DESERT", "TROPICAL FOREST",
	"FLOATING CONTINENT", "INSIDE OF RUINS", "CORE OF THE PLANET", "BOSS", "ENDING", "GAME OVER / NAME ENTRY" };
static int pl_sel, pl_play = -1;            /* (the track chosen, the one playing; -1 none) */
static const char *const lives_name[4] = { "3", "2", "4", "5" };
static const char *const diff_name[4] = { "NORMAL", "EASY", "HARD", "VERY EASY" };
COLD static char *cat(char *d, const char *s) { while (*s) *d++ = *s++; *d = 0; return d; }
COLD static void line(char *b, const char *name, const char *val)
{
	char *p = cat(b, name);
	while (p - b < 17) *p++ = ' ';
	*p = 0;
	if (val) { p = cat(p, "< "); p = cat(p, val); cat(p, " >"); }
}
COLD static char *hx(char *p, uint32_t v, int n);
COLD static char *dc(char *p, uint32_t v) { char t[10]; int n = 0; if (v > 99999) v = 99999; do { t[n++] = (char)('0' + v % 10); v /= 10; } while (v); while (n) *p++ = t[--n]; *p = 0; return p; }
uint32_t gm_mem_check(int set); uint32_t gm_cell_errs(void);       /* (main.c, docs/31) */
uint32_t gm_cart_bad[2];                    /* (the CREDITS page: the cart's 4 KB blocks changed, the first one - docs/33) */
COLD static void draw(int sel, int credits)
{
	extern volatile int gm_vdp1_dirty; gm_vdp1_dirty = 1;
	cmd = cmd0;
	put_box(24, 24, 296, 216);
	char b[48];
	if (credits) {
		put_text(48, 40, "R-TYPE LEO SATURN", BANK_Y);
		put_text(48, 60, "IREM 1992 - THE ARCADE GAME", BANK_W);
		put_text(48, 74, "ITS PROGRAM TRANSLATED TO", BANK_W);
		put_text(48, 86, "THE SATURN SH-2", BANK_W);
		put_text(48, 96, "PORTED BY MICRONUT99", BANK_Y);
		put_text(48, 126, "MUSIC: SOUNDTRACK  FX: MAME", BANK_W);
		/* (docs/43: the slave's time a picture, the last 64 - layers, sprites, upload, thousands of cycles; a frame is 447) */
		{ extern volatile uint32_t gm_pavg[3]; char *q = cat(b, "PIC L "); q = dc(q, *NCV(&gm_pavg[0])); q = cat(q, " S "); q = dc(q, *NCV(&gm_pavg[1])); q = cat(q, " U "); q = dc(q, *NCV(&gm_pavg[2])); put_text(48, 116, b, BANK_G); }
		/* (docs/38: the SCSP's sample clock in Hz - at the load, the slave's last count, its counts off by over a tenth) */
		{ extern volatile uint32_t gm_snd_hz[4]; char *q = cat(b, "SND "); q = dc(q, *NCV(&gm_snd_hz[0])); q = cat(q, " NOW "); q = dc(q, *NCV(&gm_snd_hz[1])); q = cat(q, " BAD "); q = hx(q, *NCV(&gm_snd_hz[2]), 2); put_text(48, 106, b, BANK_G); }
		/* (docs/35, the paged code: pieces brought into RAM, their KB, the times the cache was gone through, reads of
		   the cart made again, pieces read again from the CD - bad ones after the slash) */
		{ extern struct pg_stat pg_stat; extern volatile uint32_t gm_repairs, gm_repair_bad; const volatile struct pg_stat *ps = (const volatile struct pg_stat *)NCV(&pg_stat);
		  char *q = cat(b, "PG "); q = hx(q, ps->loads, 5); *q++ = ' '; q = hx(q, ps->bytes >> 10, 4); q = cat(q, " G "); q = hx(q, ps->gc, 3);
		  q = cat(q, " R "); q = hx(q, ps->reread, 2); q = cat(q, " CD "); q = hx(q, *NCV(&gm_repairs), 2); *q++ = '/'; q = hx(q, *NCV(&gm_repair_bad), 1); put_text(48, 140, b, BANK_G); }
		/* (the run's counts, for a photograph - docs/29: the program's frames, the pictures, the blanks; the
		   instructions the fallback ran and its longest run. docs/32: SPEED - the program's frames a second over the
		   last 64 blanks of play, LOW the least since the start, H the interrupts held back from a running handler, R the
		   times the blanks stopped and came back) */
		{ extern volatile uint32_t gm_frame_no, gm_vbl, gm_fallbacks, gm_fb_long, gm_speed, gm_speed_min, gm_irq_held, gm_revive;
		  char *q = b; *q++ = 'F'; *q++ = ' '; q = hx(q, *NCV(&gm_frame_no), 6); *q++ = ' '; *q++ = 'P'; *q++ = ' '; q = hx(q, *NCV(&gm_stat[1]), 6);
		  *q++ = ' '; *q++ = 'V'; *q++ = ' '; q = hx(q, *NCV(&gm_vbl), 6);
		  /* (docs/40: Y - the sprite pictures shown while a long picture's layers were made; Z, below - the blanks such a pass found too late) */
		  { extern volatile uint32_t gm_ysp[4]; q = cat(q, " Y "); q = hx(q, *NCV(&gm_ysp[1]), 4); }
		  put_text(48, 152, b, BANK_G);
		  /* (docs/39: S - the pictures the slave took over 491,000 cycles to convert, a frame and a tenth, and its longest in ms) */
		  { extern volatile uint32_t gm_conv_hist[18]; q = b; *q++ = 'F'; *q++ = 'B'; *q++ = ' '; q = hx(q, *NCV(&gm_fallbacks), 8); *q++ = ' '; *q++ = 'L'; *q++ = ' '; q = hx(q, *NCV(&gm_fb_long), 6);
		    q = cat(q, " S "); q = hx(q, *NCV(&gm_conv_hist[15]), 4); *q++ = ' '; q = dc(q, *NCV(&gm_conv_hist[17]) / 26874); put_text(48, 162, b, BANK_G); }
		  uint32_t sp = *NCV(&gm_speed), lo = *NCV(&gm_speed_min); if (sp > 99) sp = 99; if (lo > 99) lo = 99;
		  q = cat(b, "SPEED "); *q++ = (char)('0' + sp / 10); *q++ = (char)('0' + sp % 10); q = cat(q, " LOW "); *q++ = (char)('0' + lo / 10); *q++ = (char)('0' + lo % 10);
		  q = cat(q, " H "); q = hx(q, *NCV(&gm_irq_held), 4); q = cat(q, " R "); q = hx(q, *NCV(&gm_revive), 2);
		  { extern volatile uint32_t gm_ysp[4]; uint32_t z = *NCV(&gm_ysp[2]); q = cat(q, " Z "); q = hx(q, z > 255 ? 255 : z, 2); }
		  put_text(48, 172, b, BANK_Y); }
		/* (docs/37: T, S - the pictures that found no cell for a tile, for a sprite) */
		{ extern volatile uint32_t gm_cell_stat[6]; char *q = cat(b, "M "); if (credits == 1) cat(q, "..."); else { q = hx(q, (uint32_t)credits & 0x7fffffffu, 8); *q++ = ' '; q = hx(q, gm_cell_errs(), 8); q = cat(q, " T "); q = hx(q, *NCV(&gm_cell_stat[0]), 4); q = cat(q, " S "); q = hx(q, *NCV(&gm_cell_stat[1]), 2); } put_text(48, 182, b, BANK_G); }
		{ extern uint32_t gm_cart_bad[2]; char *q = cat(b, "CART "); if (credits == 1) cat(q, "..."); else { extern volatile uint32_t gm_spr_kept, gm_nl_big; q = hx(q, gm_cart_bad[0], 4); *q++ = ' '; q = hx(q, gm_cart_bad[1], 8); q = cat(q, " K "); q = hx(q, *NCV(&gm_spr_kept), 4); q = cat(q, " N "); hx(q, *NCV(&gm_nl_big), 2); } put_text(48, 192, b, BANK_G); }
		put_text(48, 204, "B - BACK", BANK_G);
	} else {
		put_text(40, 32, "OPTIONS", BANK_Y);
		for (int i = 0; i < M_N; i++) {
			const char *nm = "", *v = 0;
			switch (i) {
			case M_RESUME: nm = "RESUME"; break;
			case M_LIVES: nm = "LIVES"; v = lives_name[gm_opt[O_LIVES] & 3]; break;
			case M_DIFF: nm = "DIFFICULTY"; v = diff_name[gm_opt[O_DIFF] & 3]; break;
			case M_CONT: nm = "CONTINUE"; v = gm_opt[O_NOCONT] ? "OFF" : "ON"; break;
			case M_CREDLIM: { static char cn[2]; nm = "CREDIT LIMIT"; cn[0] = (char)('0' + (gm_opt[O_CREDLIM] % 10)); cn[1] = 0; v = gm_opt[O_CREDLIM] ? cn : "FREE"; break; }   /* (docs/56) */
			case M_DEMO: nm = "DEMO SOUNDS"; v = gm_opt[O_NODEMO] ? "OFF" : "ON"; break;
			case M_AUTO: nm = "AUTOFIRE"; v = gm_opt[O_AUTO] ? "ON" : "OFF"; break;
			case M_DIAG: nm = "SCREEN DIAGS"; v = gm_opt[O_DIAG] ? "ON" : "OFF"; break;   /* (docs/45: the slave's figures over the picture) */
			case M_CREDITS: nm = "CREDITS"; break;
			case M_MUSIC: { static char tn[4]; nm = "MUSIC PLAYER"; tn[0] = (char)('0' + (pl_sel + 2) / 10); tn[1] = (char)('0' + (pl_sel + 2) % 10); tn[2] = 0; v = tn; break; }
			default: nm = cheats[i - M_CHEAT].name; v = (gm_opt[O_CHEATS] >> (i - M_CHEAT)) & 1 ? "ON" : "OFF"; break;
			}
			char *p = cat(b, i == sel ? "> " : "  ");
			line(p, nm, v);
			put_text(40, 50 + i * 10, b, i == sel ? BANK_Y : BANK_W);   /* (docs/56: 10 lines apart - 13 rows) */
		}
		if (sel == M_MUSIC) {                   /* (the track's title; A plays it, A again stops it) */
			char *p = cat(b, pl_play == pl_sel ? "PLAYING " : "A - PLAY ");
			cat(p, song_name[pl_sel]);
			put_text(40, 188, b, pl_play == pl_sel ? BANK_Y : BANK_G);
		} else put_text(40, 188, "LIVES ETC. FROM THE NEXT GAME", BANK_G);
		put_text(40, 204, "PORTED BY MICRONUT99", BANK_Y);            /* (the owner, 5 Dec) */
	}
	cmd[0] = 0x8000;
}

/* the pad's keys this frame and the last */
static uint32_t keys, keys_was;
static const jo_gamepad_keys ks[] = { JO_KEY_UP, JO_KEY_DOWN, JO_KEY_LEFT, JO_KEY_RIGHT, JO_KEY_A, JO_KEY_B, JO_KEY_C, JO_KEY_X, JO_KEY_Y, JO_KEY_Z, JO_KEY_START };
static uint32_t read_keys(void)
{
	uint32_t k = 0;
	for (unsigned i = 0; i < sizeof ks / sizeof ks[0]; i++) if (jo_is_pad1_key_pressed(ks[i])) k |= 1u << i;
	return k;
}
static uint32_t read_keys2(void)                /* (pad 2: player 2 - docs/25) */
{
	uint32_t k = 0;
	for (unsigned i = 0; i < sizeof ks / sizeof ks[0]; i++) if (jo_is_pad2_key_pressed(ks[i])) k |= 1u << i;
	return k;
}
enum { K_UP = 1, K_DOWN = 2, K_LEFT = 4, K_RIGHT = 8, K_A = 16, K_B = 32, K_C = 64, K_X = 128, K_Y = 256, K_Z = 512, K_START = 1024 };
#define PRESSED(k) ((keys & (k)) && !(keys_was & (k)))

void __jo_input_frame_start(void);
void gm_snd_push(uint8_t c);
static uint32_t key_hold;                   /* (buttons held as the menu closed: not the game's until let go) */
COLD static void menu_run(void)
{
	/* the slave done with the picture it has (its last upload stands; ours go after it) */
	for (uint32_t t = 0; *NCV(&gm_stat[0]) != *NCV(&gm_frame_no) && t < 2000000; t++) { }
	{ extern int gm_pv_on(void); for (uint32_t t = 0; gm_pv_on() && t < 2000000; t++) { } }   /* (and with that picture's colours: docs/31) */
	{ extern int gm_spr_pending(void); for (uint32_t t = 0; gm_spr_pending() && t < 2000000; t++) { } }   /* (docs/49: and the sprites' list made for it named) */
	extern volatile uint16_t *gm_vdp1_cur(void);
	volatile uint16_t *c = gm_vdp1_cur();                   /* (the list VDP1 is on: main.c, docs/32) */
	for (int i = 0; i < 1700 && !(c[0] & 0x8000); i++) c += 16;
	cmd0 = c;
	uint16_t keep[3 * 16];
	for (int b = 0; b < 3; b++) for (int i = 0; i < 16; i++) keep[b * 16 + i] = VDP2_CRAM[(BANK_G + b) * 16 + i];
	VDP2_CRAM[BANK_W * 16 + 1] = 0x7FFF; VDP2_CRAM[BANK_W * 16 + 2] = 0x2842;
	VDP2_CRAM[BANK_Y * 16 + 1] = 0x03FF; VDP2_CRAM[BANK_G * 16 + 1] = 0x4A52;
	gm_snd_push(0xFE);                          /* (snd.c: the music's level down, the effects off) */
	uint8_t was[8]; for (int i = 0; i < 8; i++) was[i] = gm_opt[i];
	int sel = 0, credits = 0, redraw = 1;
	keys_was = 0xffffffffu;                     /* (START still held: not taken again) */
	for (;;) {
		if (redraw) { draw(sel, credits); redraw = 0; }
		uint32_t v = *NCV(&gm_vbl);
		while (*NCV(&gm_vbl) == v) { }
		__jo_input_frame_start();
		keys = read_keys();
		if (credits) {
			if (PRESSED(K_B | K_A | K_C | K_START)) { credits = 0; redraw = 1; }
			/* (docs/45: X no longer sets the tests of main.c gm_test - V24 on the console: X pressed on this page left
			   test 2, a picture every second frame, on in the ruins and the recording at 30 pictures a second) */
			keys_was = keys; continue; }
		if (PRESSED(K_UP)) { sel = (sel + M_N - 1) % M_N; redraw = 1; }
		if (PRESSED(K_DOWN)) { sel = (sel + 1) % M_N; redraw = 1; }
		int d = PRESSED(K_RIGHT) || PRESSED(K_A) || PRESSED(K_C) ? 1 : PRESSED(K_LEFT) ? -1 : 0;
		int go = PRESSED(K_A) || PRESSED(K_C) || PRESSED(K_START);
		if (PRESSED(K_B)) break;                    /* (B: back to the game) */
		if (sel == M_MUSIC && (d || go)) {        /* (left / right a track, A / C / START plays it or stops it) */
			redraw = 1;
			if (PRESSED(K_RIGHT)) pl_sel = (pl_sel + 1) % N_SONG;
			else if (PRESSED(K_LEFT)) pl_sel = (pl_sel + N_SONG - 1) % N_SONG;
			else if (go) { if (pl_play == pl_sel) { gm_snd_push(0xEF); pl_play = -1; } else { gm_snd_push((uint8_t)(0xE0 + pl_sel)); pl_play = pl_sel; } }
			keys_was = keys; continue;
		}
		if (d || go) {
			redraw = 1;
			if (sel == M_RESUME && go) break;
			if (sel == M_CREDITS && go) { credits = 1; draw(sel, credits); credits = (int)(gm_mem_check(0) | 0x80000000u);
			                              { extern int gm_fine_check(uint32_t *, int); uint32_t e[3] = { 0, 0, 0 }; gm_cart_bad[0] = (uint32_t)gm_fine_check(e, 1); gm_cart_bad[1] = e[0]; } }   /* (the page, then the memory's sums on it: a second - docs/31) */
			if (d) switch (sel) {
			case M_LIVES: gm_opt[O_LIVES] = (uint8_t)((gm_opt[O_LIVES] + 4 + d) & 3); break;
			case M_DIFF: gm_opt[O_DIFF] = (uint8_t)((gm_opt[O_DIFF] + 4 + d) & 3); break;
			case M_CONT: gm_opt[O_NOCONT] ^= 1; break;
			case M_CREDLIM: gm_opt[O_CREDLIM] = (uint8_t)((gm_opt[O_CREDLIM] % 10 + 10 + d) % 10); break;
			case M_DEMO: gm_opt[O_NODEMO] ^= 1; break;
			case M_AUTO: gm_opt[O_AUTO] = !gm_opt[O_AUTO]; break;
			case M_DIAG: gm_opt[O_DIAG] ^= 1; break;
			default: if (sel >= M_CHEAT && sel < M_CHEAT + N_CHEAT) gm_opt[O_CHEATS] ^= (uint8_t)(1 << (sel - M_CHEAT)); break;
			}
		}
		keys_was = keys;
	}
	cmd0[0] = 0x8000;
	/* (docs/39: the box is still in the frame buffer VDP1 shows, and in the one it is drawing - its colours back two
	   blanks on, and in the blank. V18: one picture with the box in the game's colours, white, at every leave) */
	for (int w = 0; w < 2; w++) { uint32_t v = *NCV(&gm_vbl); while (*NCV(&gm_vbl) == v) { } }
	for (int b = 0; b < 3; b++) for (int i = 0; i < 16; i++) VDP2_CRAM[(BANK_G + b) * 16 + i] = keep[b * 16 + i];
	gm_snd_push(0xFF);                          /* (the music's level back; after the player, the game's song again - snd.c) */
	pl_play = -1;
	int ch = 0; for (int i = 0; i < 8; i++) if (gm_opt[i] != was[i]) ch = 1;
	if (ch) gm_save_options();
	/* (B or RESUME still held: not a fire or start - gm_pad_frame leaves each out until it is let go. Up to V18 the
	   game stood here until then: ten frames or so of a still picture after every menu, docs/39) */
	key_hold = K_A | K_B | K_C | K_START;
}

/* ---- each of the program's frames (main.c's hook) */
static int st_held, st_send, real_game, af;
/* (docs/56, the owner: "Add a limited credit count as an option in the pause menu". CREDIT LIMIT 1-9: the coins START
   (and X / Y / Z, and pad 2's) can put in, both pads together, until the board's credits are spent and the game is
   back at its title - then a new allotment. FREE: every tap a coin, as before) */
static int coins_used;
static int coin_ok(void)
{
	if (!gm_opt[O_CREDLIM]) return 1;
	if (coins_used >= (gm_opt[O_CREDLIM] % 10)) return 0;
	coins_used++; return 1;
}
volatile uint32_t gm_cheat_n;               /* (the frames the cheats were poked in: tools/ymir/pgrun.py) */
void gm_menu_init(void) { font_init(); }
void gm_pad_frame(void)
{
	__jo_input_frame_start();
#ifdef REPAIR_TEST                               /* (a test, docs/45: at blank REPAIR_TEST a bit of 16 longs of COLD.BIN in the cart changed, as the console's cart did - the pieces there must be repaired from the disc) */
	{ extern volatile uint32_t gm_vbl; extern void gm_abus_lock(void), gm_abus_unlock(void); static int done; if (!done && *NCV(&gm_vbl) >= REPAIR_TEST) { done = 1; gm_abus_lock();
	    for (uint32_t i = 0; i < 16; i++) *(volatile uint32_t *)(0x22400000u + 0x10000u * i + 0x804u) ^= 0x10u;
	    gm_abus_unlock(); } }
#endif
	keys = read_keys();
	if (key_hold) { key_hold &= keys; keys &= ~key_hold; }
	uint16_t p = 0xffff, c = 0xffff;
	/* (docs/42, the owner: "When entering initials the A, B and C buttons select the character. The Start Button
	   finishes the Initial entry. Up on the D pad is the same as Pressing Right and Down ... the same as Pressing left."
	   The game's state 5 is ENTER YOUR NAME (MAME): right and left go through the letters, button 1 takes one, three
	   and a pilot is done. There: A, B or C a press of button 1 (four frames, whatever AUTOFIRE says; no start, no
	   force), up with right and down with left, a tap of START button 1 again and again until the state is left - no
	   coin. Both pads.) */
	/* (docs/47, the owner: "The ABC buttons should make a selections and not end the letter selection process. The
	   Start button ends the initial letter selection only." MAME, a game over with a score for the table: state 5 is
	   GAME OVER being written (E3822 50h), then the entry (E3822 60h); E3899 is pilot 1's letters taken - and the third
	   ends the entry, the board's own rule. So on pad 1: A / B / C take a letter only on the entry and only the first
	   two (a press while GAME OVER is written, or the fire held from the play, took letters before); START takes the
	   rest, one at a time, until three are taken. Pad 2 as before.) */
	if (gm_save_ready() && gm_peek(GAME_STATE) == 5) {
		static int b_send[2], fin[2]; static uint32_t was2;
		uint32_t k2 = read_keys2(), kk[2] = { keys, k2 }, ww[2] = { keys_was, was2 };
		int on = gm_peek(NE_PHASE) == 0x60, taken = gm_peek(NE_TAKEN);
		for (int j = 0; j < 2; j++) {
			uint32_t k = kk[j], w = ww[j]; int sh = 8 * j;
			if (k & (K_RIGHT | K_UP)) p &= (uint16_t)~(0x01 << sh);
			if (k & (K_LEFT | K_DOWN)) p &= (uint16_t)~(0x02 << sh);
			if ((k & (K_A | K_B | K_C)) && !(w & (K_A | K_B | K_C)) && (j == 1 || (on && taken < 2 && !b_send[0]))) { b_send[j] = 4; fin[j] = 0; }
			if (j == 1 && (k & K_START) && !(w & K_START)) fin[j] = 6 * 12;
			if (j == 0 && (!on || taken >= 3)) fin[0] = 0;
			if (fin[j]) { if (fin[j]-- % 12 >= 8) p &= (uint16_t)~(0x80 << sh); }
			if (b_send[j]) { b_send[j]--; p &= (uint16_t)~(0x80 << sh); }
		}
		if (keys & K_START) {
			if (++st_held == 30) { extern volatile uint32_t gm_where_m; gm_where_m = 7; menu_run(); gm_where_m = 5; st_held = -1000000; keys_was = 0; return; }
		} else {
			if (st_held > 0 && st_held < 30) fin[0] = 6 * 12;
			st_held = 0;
		}
		gm_pad1 = p; gm_coins = c; keys_was = keys; was2 = k2;
		return;
	}
	if (keys & K_RIGHT) p &= ~0x01;
	if (keys & K_LEFT) p &= ~0x02;
	if (keys & K_DOWN) p &= ~0x04;
	if (keys & K_UP) p &= ~0x08;
	if (keys & K_B) p &= ~0x40;                     /* (button 2: the force) */
	af = (af + 1) & 7;
	if ((keys & (K_A | K_C)) && (!gm_opt[O_AUTO] || af < 4)) p &= ~0x80;   /* (button 1: fire; AUTOFIRE: 7.5 a second) */
	/* (a coin: X, Y or Z - held six of the program's frames from the press, however short the tap; docs/29: on the
	   console a tap in a slow frame lasted one frame and the game did not count it) */
	/* (docs/40, the owner: "Start should add coins and A B or C start." A tap of START is a coin, every tap; a press of
	   A, B or C is player 1's start as well as what the button does in play - the board takes a start only with a credit
	   and no game of that player's running, MAME. Up to V20 a tap of START was the coin and then the start.) */
	static int coin_send;
	if (PRESSED(K_X | K_Y | K_Z) && coin_ok()) coin_send = 6;
	if (PRESSED(K_A | K_B | K_C)) st_send = 6;
	if (keys & K_START) {
		if (++st_held == 30) { extern volatile uint32_t gm_where_m; gm_where_m = 7; menu_run(); gm_where_m = 5; st_held = -1000000; keys_was = 0; return; }
	} else {
		if (st_held > 0 && st_held < 30 && coin_ok()) coin_send = 6;      /* (a tap: a coin, six frames) */
		st_held = 0;
	}
	if (coin_send) { coin_send--; c &= ~0x04; }
	if (st_send) { st_send--; c &= ~0x01; }
	/* (pad 2, MAME's P1_P2 high byte: right 0100h, left 0200h, down 0400h, up 0800h, button 2 4000h, button 1 8000h;
	   COINS_DSW3 coin 2 08h - its START, X, Y, Z; 2 Players Start 02h - its A, B, C; the menu is pad 1's alone) */
	{ static uint32_t k2_was; static int st2_send; uint32_t k2 = read_keys2();
	  if (k2 & K_RIGHT) p &= ~0x0100;
	  if (k2 & K_LEFT) p &= ~0x0200;
	  if (k2 & K_DOWN) p &= ~0x0400;
	  if (k2 & K_UP) p &= ~0x0800;
	  if (k2 & K_B) p &= ~0x4000;
	  if ((k2 & (K_A | K_C)) && (!gm_opt[O_AUTO] || af < 4)) p &= ~0x8000;
	  static int coin2_send;
	  if ((k2 & (K_X | K_Y | K_Z | K_START)) && !(k2_was & (K_X | K_Y | K_Z | K_START)) && coin_ok()) coin2_send = 6;   /* (pad 2: START a coin too) */
	  if ((k2 & (K_A | K_B | K_C)) && !(k2_was & (K_A | K_B | K_C))) st2_send = 6;
	  if (coin2_send) { coin2_send--; c &= ~0x08; }
	  if (st2_send) { st2_send--; c &= ~0x02; }
	  k2_was = k2; }
	gm_pad1 = p; gm_coins = c;
	keys_was = keys;
	/* the cheats: in a game a player started (the demo is in play too, but never shows the ship's launch, state 9) */
	/* (docs/37: the game's state followed with the cheats off too - a cheat switched on in the middle of a game did
	   nothing until the next game's launch) */
	if (!gm_save_ready()) return;
	int st = gm_peek(GAME_STATE);
	{ int was = real_game;
	  if (st == 9) real_game = 1; else if (st == 0) real_game = 0;
	  if (was && !real_game && gm_peek(CREDITS) == 0) coins_used = 0; }   /* (docs/56: a player's game over and no credit left - the next coins are a new allotment; not between a coin and its start, where the credits are 0 before the game's state is) */
	/* (docs/47, the owner: "music should also play with the demo sound". The board sends no song in its demos (MAME,
	   24,000 frames, DEMO SOUNDS on: only 20h at each demo's end); with DEMO SOUNDS on, the area's song is started here
	   while a demo plays (state 1, no player's game) - the song the game sends for that area byte in a player's game.
	   Asked again if snd.c is not playing it half a second on (the game's own 20h ends it at the demo's end) */
	{ static uint32_t since = 1000;
	  if (st == 1 && !real_game && !gm_opt[O_NODEMO]) {
		extern volatile uint32_t gm_snd_cur;
		unsigned a = (unsigned)gm_peek(AREA);
		uint8_t want = a < sizeof area_song ? area_song[a] : 0;
		if (want && *NCV(&gm_snd_cur) != want && ++since >= 30) { gm_snd_push(want); since = 0; }
	  } else since = 1000; }
	/* (docs/41) INVULNERABLE. Up to V21 it was MiSTer's cheat: 60h into the ship's count of frames it cannot be hit
	   (E286A) and 80h over the high byte of its flags (E27FD), each frame. That held the ship for good in the state it
	   is in after a new ship comes - the white flash's - and wrote over six other flags: on the console a second ship
	   above the screen, firing and scoring, and the 1P score standing (the owner's captures since V18; MAME with both
	   pokes: the score never counts). The game has its own switch: where a hit kills the ship (0000:0C65) it goes
	   back instead when bit 7 of the word at E0000 is set. That bit, set in a player's game and cleared outside it:
	   the ship is in its ordinary state, no flash, the score and the weapons as in any game (MAME, 10,000 frames:
	   no ship lost, 72,900 points). */
	{ int inv = (gm_opt[O_CHEATS] >> 1) & 1 && st == 1 && real_game;
	  uint8_t b = (uint8_t)gm_peek(0xE0000), w = inv ? (uint8_t)(b | 0x80) : (uint8_t)(b & ~0x80);
	  if (w != b) gm_poke(0xE0000, w); }
	if (st != 1 || !real_game) return;
	/* (docs/39: V18's SHIP FLASH switch is gone - the owner: "Remove the toggle and make the arcade setting the default".
	   The ship flashes white while it cannot be hit, as the board shows it; O_NOFLASH's byte of the save is not used) */
	if (!gm_opt[O_CHEATS]) return;
	for (int k = 0; k < N_CHEAT; k++) if ((gm_opt[O_CHEATS] >> k) & 1)
		for (int j = 0; j < 2; j++) if (cheats[k].p[j].a) gm_poke(cheats[k].p[j].a, cheats[k].p[j].v);
	gm_cheat_n++;
}

/* ---- the stop report (docs/22): drawn when the master or the slave has stood 3 s - by the other one, or by the
   master's blank interrupt (crash.c in main.c / glue.c). A photograph of it says where the console stopped. */
COLD static char *hx(char *p, uint32_t v, int n) { for (int i = n - 1; i >= 0; i--) *p++ = "0123456789ABCDEF"[(v >> (4 * i)) & 15]; *p = 0; return p; }
COLD void gm_report(int who, const uint32_t *v, int n, const uint32_t *r, int nr)
{
	extern volatile int gm_vdp1_dirty; gm_vdp1_dirty = 1;
	/* (docs/31-32: the master's SH-2 PC and PR at the last two blanks; MEMORY CHANGED - the 64 KB blocks whose sum is
	   not the load's << 16, the first one's address >> 16, bit 31 once they are summed; CELL BAD - a cell's source read
	   twice and not the same, a cell read back not as written; LOAD BAD - blocks not as the build's sums, VRAM rows the
	   write counts missed; STACK LOW - each CPU's lowest stack word used, its low 16 bits; EXCEPTION - a CPU exception's
	   vector on the master and the slave (11: the master found by the slave's NMI), its PC, PR, SR, SP, the code at
	   PC - 4 and PC, and on the right R0-R14) */
	static const char *const nm[] = { "V33 PS:IP", "AT M S", "M92 FRAMES", "PICTURES", "VBLANKS",
	                                  "FALLBACK", "FB FROM", "V33 SP", "MASTER PC", "MASTER PC-1", "MASTER PR",
	                                  "MEM CHANGED", "CELL BAD", "LOAD BAD", "STACK LOW",
	                                  "EXC M S", "EXC PC", "EXC PR", "EXC SR", "EXC SP", "CODE PC-4", "CODE PC" };
	/* (the right column: the exception's or the NMI's R0-R14; IF - the V33's IF, interrupt hold, interrupt asked for;
	   W32 - the word at E0032, the controller's mask, the board's line; IST - the SCU's interrupts waiting; IMS - the
	   Boot ROM's copy of the SCU's mask; WHY - main.c report()'s reason << 16, 1 drawn by the slave; HLD - interrupts
	   held back (glue.c); REV - blanks revived << 24, the mask's copy and IST then) */
	static const char *const rn[] = { "R0", "R1", "R2", "R3", "R4", "R5", "R6", "R7", "R8", "R9", "R10", "R11", "R12", "R13", "R14",
	                                  "IF", "W32", "IST", "IMS", "WHY", "HLD", "REV" };
	VDP2_CRAM[BANK_W * 16 + 1] = 0x7FFF; VDP2_CRAM[BANK_W * 16 + 2] = 0x0010;
	VDP2_CRAM[BANK_Y * 16 + 1] = 0x03FF; VDP2_CRAM[BANK_G * 16 + 1] = 0x4A52;
	{ extern void gm_vdp1_first(void); gm_vdp1_first(); }
	cmd = (volatile uint16_t *)VDP1_VRAM + 48;
	put_box(8, 16, 312, 230);
	put_text(16, 24, who ? "STOPPED - THE SLAVE CPU" : "STOPPED - THE MASTER CPU", BANK_Y);
	char b[48];
	for (int i = 0; i < n && i < 22; i++) {
		char *p = cat(b, nm[i]);
		while (p - b < 12) *p++ = ' ';
		hx(p, v[i], 8);
		put_text(16, 36 + 8 * i, b, i >= 15 && v[15] ? BANK_Y : BANK_W);
		if (i < nr) { p = cat(b, rn[i]); while (p - b < 4) *p++ = ' '; hx(p, r[i], 8); put_text(196, 36 + 8 * i, b, i < 15 ? BANK_G : BANK_W); }
	}
	put_text(16, 216, "R-TYPE LEO V" GM_VER " - PHOTOGRAPH THIS", BANK_G);
	cmd[0] = 0x8000;
}
/* the report's other page (docs/33): the cart's 4 KB blocks that are not as loaded - address, the sum's difference, the
   xors' difference (main.c gm_fine_check; tools/game/fsum.py works out the long) */
COLD void gm_report2(int bad, const uint32_t *ev, int n)
{
	extern volatile int gm_vdp1_dirty; gm_vdp1_dirty = 1;
	VDP2_CRAM[BANK_W * 16 + 1] = 0x7FFF; VDP2_CRAM[BANK_W * 16 + 2] = 0x0010;
	VDP2_CRAM[BANK_Y * 16 + 1] = 0x03FF; VDP2_CRAM[BANK_G * 16 + 1] = 0x4A52;
	{ extern void gm_vdp1_first(void); gm_vdp1_first(); }
	cmd = (volatile uint16_t *)VDP1_VRAM + 48;
	put_box(8, 16, 312, 230);
	char b[48]; char *p = cat(b, "CART CHANGED - 4K BLOCKS "); hx(p, (uint32_t)bad, 4);
	put_text(16, 24, b, BANK_Y);
	put_text(16, 40, "ADDRESS  SUM      XOR", BANK_G);
	for (int i = 0; i < n; i++) {
		p = hx(b, ev[3 * i], 8); *p++ = ' '; p = hx(p, ev[3 * i + 1], 8); *p++ = ' '; hx(p, ev[3 * i + 2], 8);
		put_text(16, 52 + 11 * i, b, BANK_W);
	}
	put_text(16, 216, "R-TYPE LEO V" GM_VER " - PHOTOGRAPH THIS TOO", BANK_G);
	cmd[0] = 0x8000;
}
