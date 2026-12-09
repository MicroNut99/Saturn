/* save.c - R-Type Leo Saturn, the game build (docs/21): the high scores kept in the Saturn's own backup RAM, as MAME's
   hiscore plugin keeps them (hiscore.dat: 0xE221E, 0x38 bytes, first 0x40 last 0x20; 0xE2256, 3 bytes, 0x40 .. 0x01 -
   R-Type Leo 32X MD+FX docs/11 measured that the game draws its HI score from these after a reset).
   On the master, in the program's frame hook: every half second the table is looked at; once it has been seen not
   ready (the RAM test) and then ready, the saved bytes are put in; after that a change that stands 3 s is saved (Jo
   Engine's backup: the BIOS's library, file RTYPELEO_HI). */
#include <jo/jo.h>
#include "rt.h"
#include "game.h"

struct hse { uint32_t a; int n; uint8_t first, last; };
static const struct hse hs_tab[] = { { 0xE221E, 0x38, 0x40, 0x20 }, { 0xE2256, 3, 0x40, 0x01 } };
#define HS_N 59
/* (docs/37: the record was 72 bytes with six options at 65-70 and its sum at 70-71 - the sixth, AUTOFIRE, was the sum's
   high byte when read back: on by itself after a save, and not to be switched off. Now 76 bytes, eight options at
   65-72, the sum at 74-75; a 72-byte record is still read: its table and first five options) */
#define REC_OLD 72
#define REC_N 76                                /* 'RTL1', version, flags (bit 0: the table), 59 bytes, the options (65-72), sum */
#define REC_OPT 65
extern uint8_t gm_opt[8];
static uint8_t rec[REC_N];
static int rec_ok, hs_state, hs_seen_not, hs_dirty;
static uint32_t hs_t, hs_dirty_t;
static uint8_t hs_last[HS_N];
volatile uint32_t gm_save_stat;                  /* (main.c's figures: 0x10 mounted, 0x20 loaded, 0x100 put in, + saves) */

static uint8_t rd(uint32_t a) { return v33_e[(a - V33_HWLO) ^ 1]; }
static void wr(uint32_t a, uint8_t d) { v33_e[(a - V33_HWLO) ^ 1] = d; }
uint8_t gm_peek(uint32_t a) { return rd(a); }
void gm_poke(uint32_t a, uint8_t d) { wr(a, d); }
int gm_save_ready(void) { return hs_state != 0; }   /* (the game's RAM test done: the cheats may be poked - MD+FX docs/41) */
static int ready(void)
{
	for (unsigned e = 0; e < sizeof hs_tab / sizeof hs_tab[0]; e++)
		if (rd(hs_tab[e].a) != hs_tab[e].first || rd(hs_tab[e].a + (uint32_t)hs_tab[e].n - 1) != hs_tab[e].last) return 0;
	return 1;
}
static void hs_read(uint8_t *d)
{
	int k = 0;
	for (unsigned e = 0; e < sizeof hs_tab / sizeof hs_tab[0]; e++) for (int i = 0; i < hs_tab[e].n; i++) d[k++] = rd(hs_tab[e].a + (uint32_t)i);
}
static uint16_t sum_n(const uint8_t *r, int n) { uint16_t s = 0; for (int i = 0; i < n - 2; i++) s = (uint16_t)(s + r[i] * (i + 1)); return s; }
static uint16_t sum(const uint8_t *r) { return sum_n(r, REC_N); }

static char fname[] = "RTYPELEO_HI", comment[] = "HI SCORES";
void gm_save_init(void)
{
	if (!jo_backup_mount(JoInternalMemoryBackup)) return;
	gm_save_stat |= 0x10;
	unsigned int len = 0;
	uint8_t *c = (uint8_t *)jo_backup_load_file_contents(JoInternalMemoryBackup, fname, &len);
	if (!c) return;
	if ((len == REC_N || len == REC_OLD) && c[0] == 'R' && c[1] == 'T' && c[2] == 'L' && c[3] == '1' && sum_n(c, (int)len) == (uint16_t)(c[len - 2] << 8 | c[len - 1])) {
		for (int i = 0; i < REC_N; i++) rec[i] = (unsigned)i < len - 2 && (len == REC_N || i < REC_OPT + 5) ? c[i] : 0;
		rec_ok = 1; gm_save_stat |= 0x20;
		for (int i = 0; i < 8; i++) gm_opt[i] = rec[REC_OPT + i];
		gm_opt[5] = gm_opt[5] != 0; gm_opt[6] = gm_opt[6] != 0;
		{ uint8_t v = gm_opt[7]; gm_opt[7] = (v & 0xF0) == 0xC0 && (v & 15) <= 9 ? (uint8_t)(v & 15) : 0; }   /* (docs/56: CREDIT LIMIT kept as C0h + n; the byte V18's SHIP FLASH left is FREE) */
	}
	jo_free(c);
}
static void save_write(void)
{
	rec[0] = 'R'; rec[1] = 'T'; rec[2] = 'L'; rec[3] = '1'; rec[4] = 2; rec[5] = (uint8_t)(hs_state ? 1 : (rec[5] & 1));
	if (hs_state) for (int i = 0; i < HS_N; i++) rec[6 + i] = hs_last[i];
	for (int i = 0; i < 8; i++) rec[REC_OPT + i] = gm_opt[i];
	rec[REC_OPT + 7] = (uint8_t)(0xC0 | (gm_opt[7] % 10));
	uint16_t s = sum(rec); rec[REC_N - 2] = (uint8_t)(s >> 8); rec[REC_N - 1] = (uint8_t)s;
	jo_backup f; jo_backup_init_file(&f);
	f.backup_device = JoInternalMemoryBackup; f.fname = fname; f.comment = comment; f.contents = rec; f.content_size = REC_N;
	f.save_timestamp = 1;                       /* (no clock read: the SMPC is the pads' at each blank) */
	if (jo_backup_save(&f)) { rec_ok = 1; gm_save_stat++; }
}
/* the menu closed with an option changed (menu.c) */
void gm_save_options(void) { if (gm_save_stat & 0x10) save_write(); }
/* each of the program's frames (glue.c's hook, main.c): n counts them */
void gm_save_step(uint32_t n)
{
	if (n - hs_t < 30) return;                  /* (without the backup RAM too: hs_state says the RAM test is done - the cheats wait for it) */
	hs_t = n;
	if (hs_state == 0) {
		if (!ready()) { hs_seen_not = 1; return; }
		if (!hs_seen_not) return;
		if (rec_ok && (rec[5] & 1)) {               /* the saved table into the game's */
			int k = 0;
			for (unsigned e = 0; e < sizeof hs_tab / sizeof hs_tab[0]; e++) for (int i = 0; i < hs_tab[e].n; i++) wr(hs_tab[e].a + (uint32_t)i, rec[6 + k++]);
			gm_save_stat |= 0x100;
		}
		hs_read(hs_last); hs_state = 1;
#ifdef SAVE_TEST                                    /* (a test without a pad: a new top score, 0x99 0x99 0x09, once) */
		if (!rec_ok) { wr(0xE2256, 0x09); wr(0xE2257, 0x99); wr(0xE2258, 0x99); }
#endif
		return;
	}
	uint8_t cur[HS_N]; int d = 0;
	hs_read(cur);
	for (int i = 0; i < HS_N; i++) if (cur[i] != hs_last[i]) { hs_last[i] = cur[i]; d = 1; }
	if (d) { hs_dirty = 1; hs_dirty_t = n; return; }
	if (hs_dirty && n - hs_dirty_t >= 180) { hs_dirty = 0; if (gm_save_stat & 0x10) save_write(); }
}
